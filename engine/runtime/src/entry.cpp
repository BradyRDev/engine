#include <engine_runtime/entry.h>
#include <core/log.h>
#include <core/memory.h>
#include <core/heap_allocator.h>

#if !defined(NDEBUG)
    #include <engine_platform/debug_console.h>
    #include <core/alloc_tracking.h>
#endif

namespace ENGINE {

    int RunEngine(void* nativeInstance, MainFunc e_Main) {
#if !defined(NDEBUG)
        PLATFORM::DEBUG_CON::EnableDebugConsole();
#endif

        Memory::Allocator* heap = Memory::GetHeapAllocator();
#if !defined(NDEBUG)
        Memory::TrackingSetThreadTag(Memory::AllocTag::Runtime);
#endif
        Memory::MemoryInit(heap);

        Core::Log::Init();
        int code = e_Main(nativeInstance);

#if !defined(NDEBUG)
        if(const Memory::TrackingStats* st = Memory::MemoryGetTrackingStats()) {

            if(st->liveBytes != 0) {
                Memory::MemoryDumpTrackingLive();
            }

            CORE_LOG_INFO("Heap stats: live=%llu peak=%llu allocs=%llu frees=%llu reallocs=%llu",
                (unsigned long long)st->liveBytes,
                (unsigned long long)st->peakBytes,
                (unsigned long long)st->allocCount,
                (unsigned long long)st->freeCount,
                (unsigned long long)st->reallocCount);
        }

        if(const Memory::TrackingWrapper* tw = Memory::MemoryGetTrackingWrapper()) {
            Memory::TrackingWrapperDumpByTag(*tw);
            Memory::TrackingWrapperDumpLiveTopN(*tw, 16);
        }
#endif

        
        Memory::MemoryShutdown();
        Core::Log::Shutdown();
        return code;
    }

}