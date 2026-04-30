#ifndef ENGINE_ALLOC_TRACKING_H_
#define ENGINE_ALLOC_TRACKING_H_

#include <engine_core/types.h>
#include <engine_core/memory.h>
#include <engine_core/hash_map.h>
#include <engine_core/thread_util.h>

namespace ENGINE {

#if !defined(NDEBUG)

    enum class AllocTag : u8 {
        Unknown = 0,
        Core,
        Runtime,
        Jobs,
        Render,
        Resource, 
        Count
    };

    struct TrackingRecord {
        u64 size = 0;
        u32 threadId = 0;
        AllocTag tag = AllocTag::Unknown;
        u8 _pad[3]{};
    };

    struct TrackingStats {
        u64 liveBytes = 0;
        u64 peakBytes = 0;
        u64 allocCount = 0;
        u64 freeCount = 0;
        u64 reallocCount = 0;
    };

    struct TaggedStats {
        u64 liveBytes = 0;
        u64 peakBytes = 0;
        u64 allocCount = 0;
        u64 freeCount = 0;
        u64 reallocCount = 0;
    };

    // Thread-local tagging API
    void TrackingSetThreadTag(AllocTag tag);
    AllocTag TrackingGetThreadTag();

    struct TrackingTagScope {
        AllocTag prev;
        explicit TrackingTagScope(AllocTag t);
        ~TrackingTagScope();
    };

    // Own this wrapper (store it somewhere that outlives allocations).
    struct TrackingWrapper {
        Allocator backing{};
        TrackingStats stats{};
        Allocator api{};
        const char* name = "Tracked";

        HashMap<void*, TrackingRecord> live; // ptr -> record
        bool liveInit = false;

        SpinLock lock;

        // Per-tag totals
        TaggedStats byTag[(u32)AllocTag::Count]{};

        // Optional: default tag for this allocator instance
        AllocTag defaultTag = AllocTag::Unknown;
    };

    void TrackingWrapperInit(TrackingWrapper& w, Allocator* backing, const char* name = "Tracked");
    void TrackingWrapperShutdown(TrackingWrapper& w);

    const TrackingStats& TrackingWrapperStats(const TrackingWrapper& w);

    // Existing helper (you already have it) — keep it
    void TrackingWrapperDumpLive(const TrackingWrapper& w);

    // New helpers
    void TrackingWrapperDumpByTag(const TrackingWrapper& w);
    void TrackingWrapperDumpLiveTopN(const TrackingWrapper& w, u32 topN);

#endif

}

#endif