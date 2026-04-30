#include <engine_runtime/runtime.h>
#include <engine_core/log.h>
#include <engine_core/error.h>
#include <engine_core/memory.h>
#include <engine_core/arena.h>
#include "shutdown.h"
#include <engine_platform/input.h>
#include <engine_job_system/jobs.h>
#include <engine_core/alloc_tracking.h>
#include <engine_render/render.h>

namespace ENGINE {

    void Runtime::ensureAllocator() {
        if(!this->m_alloc)
            this->m_alloc = GetDefaultAllocator();

        // Only set allocators when arrays are empty (setAllocator asserts this)
        if(this->m_inits.allocator() == nullptr) {
            this->m_inits.setAllocator(this->m_alloc);
            this->m_shutdowns.setAllocator(this->m_alloc);
            this->m_preTicks.setAllocator(this->m_alloc);
            this->m_ticks.setAllocator(this->m_alloc);
            this->m_postTicks.setAllocator(this->m_alloc);

            this->m_inits.reserve(this->m_desc.memory.initCallbackReserve);
            this->m_shutdowns.reserve(this->m_desc.memory.shutdownCallbackReserve);
            this->m_preTicks.reserve(this->m_desc.memory.preTickReserve);
            this->m_ticks.reserve(this->m_desc.memory.tickReserve);
            this->m_postTicks.reserve(this->m_desc.memory.postTickReserve);
        }
    }

    void Runtime::addInit(InitFunc fn, void* user) {
        if(!fn) return;
        ensureAllocator();
        this->m_inits.push_back({ fn, user });
    }

    void Runtime::addShutdown(ShutdownFunc fn, void* user) {
        if(!fn) return;
        ensureAllocator();
        m_shutdowns.push_back({ fn, user });
    }

    void Runtime::addUpdate(UpdatePhase phase, TickFunc fn, void* user) {
        if(!fn) return;
        ensureAllocator();

        TickCB cb{ fn, user };
        switch(phase) {
            case UpdatePhase::PreTick:  m_preTicks.push_back(cb);  break;
            case UpdatePhase::Tick:     m_ticks.push_back(cb);     break;
            case UpdatePhase::PostTick: m_postTicks.push_back(cb); break;
            default: break;
        }
    }

    void Runtime::requestQuit(i32 exitCode) {
        this->m_quitRequested = true;
        this->m_quitCode = exitCode;
    }

    int Runtime::run(void* nativeInstance) {
        this->ensureAllocator();

#if !defined(NDEBUG)
        // Main thread = runtime thread
        ENGINE::TrackingSetThreadTag(ENGINE::AllocTag::Runtime);
#endif

        ShutdownStack stack(this->m_alloc);
        stack.reserve(this->m_desc.memory.shutdownCallbackReserve + 3);

        // --- Frame arena (optional) ---
        if(this->m_desc.memory.frameArenaSize > 0) {
            const bool ok = ArenaInit(this->m_frameArena, this->m_alloc, this->m_desc.memory.frameArenaSize);
            if(!ok) {
                ENGINE_LOG_ERROR("Frame arena init failed (%llu bytes).", static_cast<unsigned long long>(this->m_desc.memory.frameArenaSize));
                stack.run();
                return static_cast<int>(ENGINE::ERROR_CODE::OutOfMemory);
            }

            this->m_frameAlloc = MakeArenaAllocator(this->m_frameArena);
            this->m_frameAlloc.name = "FrameArena";
            this->m_frameAllocEnabled = true;

            stack.push([this] {
                if(this->m_frameAllocEnabled) {
                    ArenaShutdown(this->m_frameArena);
                    this->m_frameArena = {};
                    this->m_frameAlloc = {};
                    this->m_frameAllocEnabled = false;
                }
            });
        }

        PLATFORM::Init(nativeInstance);
        stack.push([] {PLATFORM::Shutdown(); });

        PLATFORM::WindowDesc wdesc;
        wdesc.title = m_desc.title;
        wdesc.width = m_desc.width;
        wdesc.height = m_desc.height;
        wdesc.resizable = m_desc.resizable;

        ENGINE::Error err = ENGINE::PLATFORM::CreatePlatformWindow(&this->m_window, wdesc);
        if(ENGINE_FAILED(err)) {
            char buf[128];
            ENGINE::Error_ToString(err, buf, 128);
            ENGINE_LOG_ERROR("CreatePlatformWindow failed: %s", buf);
            stack.run();
            return err;
        }

        stack.push([this] {
            if(this->m_window) {
                const ENGINE::Error e = PLATFORM::DestroyPlatformWindow(this->m_window);
                if(ENGINE_FAILED(e)) {
                    char buf[128];
                    ENGINE::Error_ToString(e, buf, 128);
                    ENGINE_LOG_WARN("DestroyPlatformWindow failed: %s", buf);
                }
                this->m_window = nullptr;
            }
        });

        // ---- Renderer init ----
        ENGINE::RenderInitDesc rdesc = {};
        rdesc.windowHandle = PLATFORM::NativeHandle(this->m_window);
        rdesc.width = this->m_desc.width;
        rdesc.height = this->m_desc.height;
        rdesc.backBufferCount = 3;
#if !defined(NDEBUG)
        rdesc.enableDebug = true;
#else
        rdesc.enableDebug = false;
#endif
        rdesc.vsync = true;
        rdesc.allowTearing = true;

        if(!ENGINE::Render_Init(rdesc)) {
            ENGINE_LOG_ERROR("Render_Init failed.");
            stack.run();
            return static_cast<int>(ENGINE::ERROR_CODE::RenderInitFail);
        }

        stack.push([] {
            ENGINE::Render_Shutdown();
        });

        // ---- Job system init ----
        // Use runtime allocator (defaults to tracked heap in debug via entry.cpp)
        Allocator* jsAlloc = this->m_alloc;

        // cfg could be from m_desc.jobs if you add it to RuntimeDesc, otherwise make a local default
        JobSystemConfig cfg = this->m_desc.jobs;

        const bool ok = ENGINE::Jobs_Init(cfg, jsAlloc);
        if(!ok) {
            ENGINE_LOG_ERROR("Jobs_Init failed.");
            stack.run();
            return static_cast<int>(ERROR_CODE::OutOfMemory);
        }

        stack.push([] { Jobs_Shutdown(); });

        // Ensure shutdown callbacks run even if we early-exit
        stack.push([this] {
            for(u64 i = this->m_shutdowns.size(); i-- > 0; ) {
                const auto& cb = this->m_shutdowns[i];
                cb.fn(cb.user);
            }
        });

        this->m_clock.init();

        // Init callbacks (user systems)
        for(u64 i = 0; i < this->m_inits.size(); ++i) {
            const auto& cb = this->m_inits[i];
            if(!cb.fn(cb.user)) {
                ENGINE_LOG_ERROR("Runtime init callback failed.");
                stack.run();
                return static_cast<int>(ENGINE::ERROR_CODE::InitFail);
            }
        }

        /*
#if !defined(NDEBUG)
        if(const ENGINE::TrackingWrapper* tw = ENGINE::MemoryGetTrackingWrapper()) {
            ENGINE::TrackingWrapperDumpByTag(*tw);
            ENGINE::TrackingWrapperDumpLiveTopN(*tw, 16);
        }
#endif*/

        // Main loop
        while(true) {

            if(this->m_quitRequested)
                break;

            // Reset frame scratch at start of frame
            if(m_frameAllocEnabled) {
                ArenaReset(m_frameArena);
            }

            // 1) Clear transient input flags/deltas at start of frame
            PLATFORM::InputBeginFrame();

            // 2) Pump OS messages (this will set keyPressed/mouseDelta/etc)
            if(!PLATFORM::PumpPlatformMessages(this->m_window))
                break;

            PLATFORM::InputPollControllers();

            if(PLATFORM::WasResized(this->m_window)) {
                const u32 newWidth = PLATFORM::Width(this->m_window);
                const u32 newHeight = PLATFORM::Height(this->m_window);

                if(newWidth > 0 && newHeight > 0)
                    ENGINE::Render_Resize(newWidth, newHeight);

                PLATFORM::ClearResizedFlag(this->m_window);
            }

            // 3) Time step
            f64 dt = this->m_clock.tick();
            if(dt > this->m_desc.config.maxDeltaSeconds)
                dt = this->m_desc.config.maxDeltaSeconds;

            ENGINE::Render_BeginFrame();

            // 4) Run phases
#if !defined(NDEBUG)
            {
                ENGINE::TrackingTagScope scope(ENGINE::AllocTag::Runtime);
                for(const auto& cb : this->m_preTicks)  cb.fn(cb.user, dt);
            }
            {
                ENGINE::TrackingTagScope scope(ENGINE::AllocTag::Runtime);
                for(const auto& cb : this->m_ticks)     cb.fn(cb.user, dt);
            }
            {
                ENGINE::TrackingTagScope scope(ENGINE::AllocTag::Runtime);
                for(const auto& cb : this->m_postTicks) cb.fn(cb.user, dt);
            }
#else
            for(const auto& cb : this->m_preTicks)  cb.fn(cb.user, dt);
            for(const auto& cb : this->m_ticks)     cb.fn(cb.user, dt);
            for(const auto& cb : this->m_postTicks) cb.fn(cb.user, dt);
#endif
            ENGINE::Render_EndFrame();
            ENGINE::Render_Present();

            ENGINE::Jobs_PumpMain(256);

            // Optional throttling (maybe keep, maybe remove)
            if(this->m_desc.config.enableThrottle && this->m_desc.config.throttleMs > 0) {
                PLATFORM::SleepMs(this->m_desc.config.throttleMs);
            }
        }

        // If runtime requested quit, prefer that code; otherwise 0.
        const int exitCode = this->m_quitRequested ? static_cast<int>(this->m_quitCode) : 0;

        // Run Shutdown Stack (core shutdown + user added functions)
        stack.run();
        return exitCode;
    }

}