#ifndef ENGINE_RUNTIME_H_
#define ENGINE_RUNTIME_H_

#include <core/types.h>
#include <engine_runtime/config.h>
#include <core/clock.h>
#include <core/array.h>
#include <core/memory.h>
#include <core/arena.h>
#include <engine_platform/platform.h>
#include <engine_job_system/job_config.h>

namespace ENGINE {

    struct RuntimeDesc {
        const wchar_t* title = L"Engine";
        Core::i32 width = 1280;
        Core::i32 height = 720;
        bool resizable = true;

        RuntimeConfig config{};
        JobSystemConfig jobs{};

        struct MemoryConfig {
            Core::u64 initCallbackReserve = 8;
            Core::u64 shutdownCallbackReserve = 8;
            Core::u64 preTickReserve = 16;
            Core::u64 tickReserve = 16;
            Core::u64 postTickReserve = 16;
            Core::u64 frameArenaSize = 0; // 0 = disabled
        } memory{};
    };

    using InitFunc = bool(*)(void* user);
    using TickFunc = void(*)(void* user, Core::f64 dt);
    using ShutdownFunc = void(*)(void* user);

    enum class UpdatePhase : Core::u8 {
        PreTick = 0,    // input, OS integration, polling
        Tick = 1,       // world update, animation, physics
        PostTick = 2,   // render submit, present, debug UI
    };

    class Runtime {
    public:
        void setDesc(const RuntimeDesc& desc) { this->m_desc = desc; }

        void addInit(InitFunc fn, void* user = nullptr);
        void addShutdown(ShutdownFunc fn, void* user = nullptr);

        // Add an update callback to a specific phase
        void addUpdate(UpdatePhase phase, TickFunc fn, void* user = nullptr);

        // Convenience helpers
        void addPreTick(TickFunc fn, void* user = nullptr) { addUpdate(UpdatePhase::PreTick, fn, user); }
        void addTick(TickFunc fn, void* user = nullptr) { addUpdate(UpdatePhase::Tick, fn, user); }
        void addPostTick(TickFunc fn, void* user = nullptr) { addUpdate(UpdatePhase::PostTick, fn, user); }

        void requestQuit(Core::i32 exitCode = 0);
        bool quitRequested() const { return this->m_quitRequested; }
        Core::i32  quitCode() const { return this->m_quitCode; }

        int run(void* nativeInstance);

        PLATFORM::Window* getWindow() { return this->m_window; }
        Core::Clock& getClock() { return this->m_clock; }

        Core::Allocator* allocator() { return this->m_alloc; }
        Core::Allocator* frameAllocator() { return this->m_frameAllocEnabled ? &this->m_frameAlloc : this->m_alloc; }
        bool hasFrameArena() const { return this->m_frameAllocEnabled; }

        Core::u64 frameArenaUsed() const { return this->m_frameAllocEnabled ? Core::ArenaUsed(this->m_frameArena) : 0; }
        Core::u64 frameArenaCapacity() const { return this->m_frameAllocEnabled ? Core::ArenaCapacity(this->m_frameArena) : 0; }

    private:
        struct InitCB { InitFunc fn; void* user; };
        struct TickCB { TickFunc fn; void* user; };
        struct ShutCB { ShutdownFunc fn; void* user; };

        void ensureAllocator();

        RuntimeDesc m_desc{};
        PLATFORM::Window* m_window = nullptr;
        Core::Clock m_clock{};

        bool m_quitRequested = false;
        Core::i32  m_quitCode = 0;

        Core::Allocator* m_alloc = nullptr;
        bool m_frameAllocEnabled = false;
        Core::Arena m_frameArena{};
        Core::Allocator m_frameAlloc{};

        Core::Array<InitCB> m_inits;
        Core::Array<ShutCB> m_shutdowns;

        Core::Array<TickCB> m_preTicks;
        Core::Array<TickCB> m_ticks;
        Core::Array<TickCB> m_postTicks;
    };

}


#endif