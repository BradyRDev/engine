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

        ENGINE::Allocator* heap = ENGINE::GetHeapAllocator();
#if !defined(NDEBUG)
        ENGINE::TrackingSetThreadTag(ENGINE::AllocTag::Runtime);
#endif
        ENGINE::MemoryInit(heap);

        LOG::Init();
        int code = e_Main(nativeInstance);

#if !defined(NDEBUG)
        if(const ENGINE::TrackingStats* st = ENGINE::MemoryGetTrackingStats()) {

            if(st->liveBytes != 0) {
                ENGINE::MemoryDumpTrackingLive();
            }

            ENGINE_LOG_INFO("Heap stats: live=%llu peak=%llu allocs=%llu frees=%llu reallocs=%llu",
                (unsigned long long)st->liveBytes,
                (unsigned long long)st->peakBytes,
                (unsigned long long)st->allocCount,
                (unsigned long long)st->freeCount,
                (unsigned long long)st->reallocCount);
        }

        if(const ENGINE::TrackingWrapper* tw = ENGINE::MemoryGetTrackingWrapper()) {
            ENGINE::TrackingWrapperDumpByTag(*tw);
            ENGINE::TrackingWrapperDumpLiveTopN(*tw, 16);
        }
#endif

        
        ENGINE::MemoryShutdown();
        LOG::Shutdown();
        return code;
    }

}