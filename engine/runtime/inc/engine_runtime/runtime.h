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
        i32 width = 1280;
        i32 height = 720;
        bool resizable = true;

        RuntimeConfig config{};
        JobSystemConfig jobs{};

        struct MemoryConfig {
            u64 initCallbackReserve = 8;
            u64 shutdownCallbackReserve = 8;
            u64 preTickReserve = 16;
            u64 tickReserve = 16;
            u64 postTickReserve = 16;
            u64 frameArenaSize = 0; // 0 = disabled
        } memory{};
    };

    using InitFunc = bool(*)(void* user);
    using TickFunc = void(*)(void* user, f64 dt);
    using ShutdownFunc = void(*)(void* user);

    enum class UpdatePhase : u8 {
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

        void requestQuit(i32 exitCode = 0);
        bool quitRequested() const { return this->m_quitRequested; }
        i32  quitCode() const { return this->m_quitCode; }

        int run(void* nativeInstance);

        PLATFORM::Window* getWindow() { return this->m_window; }
        Core::Clock& getClock() { return this->m_clock; }

        Memory::Allocator* allocator() { return this->m_alloc; }
        Memory::Allocator* frameAllocator() { return this->m_frameAllocEnabled ? &this->m_frameAlloc : this->m_alloc; }
        bool hasFrameArena() const { return this->m_frameAllocEnabled; }

        u64 frameArenaUsed() const { return this->m_frameAllocEnabled ? Memory::ArenaUsed(this->m_frameArena) : 0; }
        u64 frameArenaCapacity() const { return this->m_frameAllocEnabled ? Memory::ArenaCapacity(this->m_frameArena) : 0; }

    private:
        struct InitCB { InitFunc fn; void* user; };
        struct TickCB { TickFunc fn; void* user; };
        struct ShutCB { ShutdownFunc fn; void* user; };

        void ensureAllocator();

        RuntimeDesc m_desc{};
        PLATFORM::Window* m_window = nullptr;
        Core::Clock m_clock{};

        bool m_quitRequested = false;
        i32  m_quitCode = 0;

        Memory::Allocator* m_alloc = nullptr;
        bool m_frameAllocEnabled = false;
        Memory::Arena m_frameArena{};
        Memory::Allocator m_frameAlloc{};

        Container::Array<InitCB> m_inits;
        Container::Array<ShutCB> m_shutdowns;

        Container::Array<TickCB> m_preTicks;
        Container::Array<TickCB> m_ticks;
        Container::Array<TickCB> m_postTicks;
    };

}


#endif