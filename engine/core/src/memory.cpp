#include <engine_core/memory.h>
#include <engine_core/assert.h>
#include <engine_core/bit_util.h>
#include <engine_core/alloc_tracking.h>

namespace ENGINE {

    // --- Default allocator (engine-wide) ---

    static Allocator* g_default = nullptr;

#if !defined(NDEBUG)
    static TrackingWrapper g_tracked{};
    static bool g_trackingEnabled = false;
#endif

    void MemoryInit(Allocator* backingDefault) {
        ENGINE_ASSERT(backingDefault && backingDefault->alloc && backingDefault->free);
        SetDefaultAllocator(backingDefault);

#if !defined(NDEBUG)
        // Wrap the backing allocator with tracking and make *that* the default.
        TrackingWrapperInit(g_tracked, backingDefault, "DefaultTracked");
        SetDefaultAllocator(&g_tracked.api);
        g_trackingEnabled = true;
#else
        SetDefaultAllocator(backingDefault);
#endif
    }

    void MemoryShutdown() {
        // If you ever add global memory diagnostics/shutdown checks, do it here.

#if !defined(NDEBUG)
        // No explicit shutdown required for TrackingWrapper — it just forwards.
        g_trackingEnabled = false;
        TrackingWrapperShutdown(g_tracked);
#endif
    }

#if !defined(NDEBUG)
    const TrackingWrapper* MemoryGetTrackingWrapper() {
        if(!g_trackingEnabled) return nullptr;
        return &g_tracked;
    }

    const TrackingStats* MemoryGetTrackingStats() {
        if(!g_trackingEnabled) return nullptr;
        return &TrackingWrapperStats(g_tracked);
    }

    void MemoryDumpTrackingLive() {
        const TrackingStats* st = MemoryGetTrackingStats();
        if(!st) return;

        if(st->liveBytes != 0) {
            ENGINE_LOG_WARN("=== LIVE ALLOCATIONS DETECTED (default allocator) ===");
            TrackingWrapperDumpLive(g_tracked);
        }
    }
#endif

    Allocator* GetDefaultAllocator() {
        ENGINE_ASSERT(g_default && "Default allocator not set. Call SetDefaultAllocator() during engine startup.");
        return g_default;
    }

    void SetDefaultAllocator(Allocator* a) {
        ENGINE_ASSERT(a && a->alloc && a->free && a->realloc);
        g_default = a;
    }

    void* Alloc(Allocator* a, u64 size, u64 align) {
        ENGINE_ASSERT(IsPow2(align));
        if(!a || !a->alloc)
            return nullptr;
        return a->alloc(a, size, align);
    }

    void Free(Allocator* a, void* ptr, u64 size, u64 align) {
        ENGINE_ASSERT(IsPow2(align));
        if(!a || !a->free)
            return;
        a->free(a, ptr, size, align);
    }

    void* Realloc(Allocator* a, void* ptr, u64 oldSize, u64 newSize, u64 align) {
        ENGINE_ASSERT(IsPow2(align));
        if(!a || !a->realloc)
            return nullptr;
        return a->realloc(a, ptr, oldSize, newSize, align);
    }

    // --- Default-allocator convenience wrappers ---

    void* Alloc(u64 size, u64 align) {
        return Alloc(GetDefaultAllocator(), size, align);
    }

    void Free(void* ptr, u64 size, u64 align) {
        Free(GetDefaultAllocator(), ptr, size, align);
    }

    void* Realloc(void* ptr, u64 oldSize, u64 newSize, u64 align) {
        return Realloc(GetDefaultAllocator(), ptr, oldSize, newSize, align);
    }

}