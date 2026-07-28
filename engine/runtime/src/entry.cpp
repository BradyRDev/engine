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

        Core::Allocator* heap = Core::GetHeapAllocator();
#if !defined(NDEBUG)
        Core::TrackingSetThreadTag(Core::AllocTag::Runtime);
#endif
        Core::MemoryInit(heap);

        Core::Log::Init();
        int code = e_Main(nativeInstance);

#if !defined(NDEBUG)
        if(const Core::TrackingStats* st = Core::MemoryGetTrackingStats()) {

            if(st->liveBytes != 0) {
                Core::MemoryDumpTrackingLive();
            }

            CORE_LOG_INFO("Heap stats: live=%llu peak=%llu allocs=%llu frees=%llu reallocs=%llu",
                (unsigned long long)st->liveBytes,
                (unsigned long long)st->peakBytes,
                (unsigned long long)st->allocCount,
                (unsigned long long)st->freeCount,
                (unsigned long long)st->reallocCount);
        }

        if(const Core::TrackingWrapper* tw = Core::MemoryGetTrackingWrapper()) {
            Core::TrackingWrapperDumpByTag(*tw);
            Core::TrackingWrapperDumpLiveTopN(*tw, 16);
        }
#endif

        
        Core::MemoryShutdown();
        Core::Log::Shutdown();
        return code;
    }

}