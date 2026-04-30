#include <engine_core/alloc_tracking.h>
#include <engine_core/assert.h>

namespace ENGINE {

#if !defined(NDEBUG)

    // ------------------------------------------------------------
    // TLS Tagging
    // ------------------------------------------------------------

    static thread_local AllocTag t_allocTag = AllocTag::Unknown;

    void TrackingSetThreadTag(AllocTag tag) {
        t_allocTag = tag;
    }

    AllocTag TrackingGetThreadTag() {
        return t_allocTag;
    }

    TrackingTagScope::TrackingTagScope(AllocTag t)
        : prev(TrackingGetThreadTag()) {
        TrackingSetThreadTag(t);
    }

    TrackingTagScope::~TrackingTagScope() {
        TrackingSetThreadTag(prev);
    }

    // ------------------------------------------------------------
    // Helpers
    // ------------------------------------------------------------

    static inline u32 TagIndex(AllocTag t) {
        const u32 idx = (u32)t;
        const u32 max = (u32)AllocTag::Count;
        return (idx < max) ? idx : 0u;
    }

    static inline const char* TagName(AllocTag t) {
        switch(t) {
            case AllocTag::Unknown:  return "Unknown";
            case AllocTag::Core:     return "Core";
            case AllocTag::Runtime:  return "Runtime";
            case AllocTag::Jobs:     return "Jobs";
            case AllocTag::Render:   return "Render";
            case AllocTag::Resource: return "Resource";
            default: return "Unknown";
        }
    }

    static inline AllocTag ResolveTag(const TrackingWrapper* w) {
        AllocTag t = TrackingGetThreadTag();
        if(t == AllocTag::Unknown && w)
            t = w->defaultTag;
        return t;
    }

    // ------------------------------------------------------------
    // Allocator Hooks
    // ------------------------------------------------------------


    static void* TAlloc(Allocator* a, u64 size, u64 align) {
        auto* w = static_cast<TrackingWrapper*>(a->user);

        // Hardening: alignment minimum
        if(align < (u64)alignof(void*)) align = (u64)alignof(void*);

        // Allocate from backing first
        void* p = w->backing.alloc(&w->backing, size ? size : 1, align);
        if(!p) {
            ENGINE_LOG_ERROR("TAlloc backing FAILED: size=%llu align=%llu backing=%s (%p)",
                (unsigned long long)size,
                (unsigned long long)align,
                w->backing.name ? w->backing.name : "Backing",
                (void*)&w->backing);
            return nullptr;
        }

        // Bookkeeping should never make us fail the allocation
        {
            SpinLockGuard g(w->lock);

            w->stats.allocCount++;
            w->stats.liveBytes += size;
            if(w->stats.liveBytes > w->stats.peakBytes)
                w->stats.peakBytes = w->stats.liveBytes;

            const AllocTag tag = ResolveTag(w);
            TaggedStats& ts = w->byTag[TagIndex(tag)];
            ts.allocCount++;
            ts.liveBytes += size;
            if(ts.liveBytes > ts.peakBytes)
                ts.peakBytes = ts.liveBytes;

            if(w->liveInit) {
                TrackingRecord rec{};
                rec.size = size;
                rec.threadId = ThreadId();
                rec.tag = tag;

                // IMPORTANT: don't treat bool return as failure (false can mean overwrite)
                (void)w->live.insert_or_assign(p, rec);
            }
        }

        return p;
    }

    static void TFree(Allocator* a, void* ptr, u64 size, u64 align) {
        auto* w = static_cast<TrackingWrapper*>(a->user);

        if(ptr) {
            SpinLockGuard g(w->lock);

            w->stats.freeCount++;

            ENGINE_ASSERT(size != 0 && "Tracking allocator requires sized Free(ptr, size) for accurate stats");
            ENGINE_ASSERT(w->liveInit);

            TrackingRecord* rec = w->live.find(ptr);
            if(!rec) {
                ENGINE_LOG_ERROR("Tracking free untracked: ptr=%p size=%llu align=%llu",
                    ptr, (unsigned long long)size, (unsigned long long)align);
                ENGINE_LOG_ERROR("Tracking live map size=%llu", (unsigned long long)w->live.size());
            }
            ENGINE_ASSERT(rec && "Free of pointer not tracked by this allocator (wrong allocator or double free)");
            ENGINE_ASSERT(rec->size == size && "Free size mismatch vs tracked allocation size");

            const AllocTag tag = rec->tag;

            ENGINE_ASSERT(w->stats.liveBytes >= size && "Tracking allocator underflow: Free size exceeds liveBytes");
            w->stats.liveBytes -= size;

            TaggedStats& ts = w->byTag[TagIndex(tag)];
            ts.freeCount++;
            ENGINE_ASSERT(ts.liveBytes >= size && "Tracking allocator underflow: Free size exceeds tag liveBytes");
            ts.liveBytes -= size;

            ENGINE_ASSERT(w->live.erase(ptr));
        }

        Free(&w->backing, ptr, size, align);
    }

    static void* TRealloc(Allocator* a, void* ptr, u64 oldSize, u64 newSize, u64 align) {
        auto* w = static_cast<TrackingWrapper*>(a->user);

        if(align < (u64)alignof(void*)) align = (u64)alignof(void*);

        // Standard realloc semantics:
        // - ptr == nullptr => allocate new
        // - newSize == 0   => free and return nullptr
        if(ptr == nullptr) {
            {
                SpinLockGuard g(w->lock);
                w->stats.reallocCount++;
                w->byTag[TagIndex(ResolveTag(w))].allocCount++;
            }

            void* p = Alloc(&w->backing, newSize ? newSize : 1, align);
            if(!p) return nullptr;

            {
                SpinLockGuard g(w->lock);

                w->stats.liveBytes += newSize;
                if(w->stats.liveBytes > w->stats.peakBytes)
                    w->stats.peakBytes = w->stats.liveBytes;

                const AllocTag tag = ResolveTag(w);
                TaggedStats& ts = w->byTag[TagIndex(tag)];
                ts.liveBytes += newSize;
                if(ts.liveBytes > ts.peakBytes)
                    ts.peakBytes = ts.liveBytes;

                ENGINE_ASSERT(w->liveInit);
                TrackingRecord rec{};
                rec.size = newSize;
                rec.threadId = ThreadId();
                rec.tag = tag;

                (void)w->live.insert_or_assign(p, rec);
            }

            return p;
        }

        if(newSize == 0) {
            {
                SpinLockGuard g(w->lock);
                w->stats.reallocCount++;

                ENGINE_ASSERT(oldSize != 0 && "Tracking realloc free requires oldSize when ptr != nullptr");
                ENGINE_ASSERT(w->liveInit);

                TrackingRecord* rec = w->live.find(ptr);
                ENGINE_ASSERT(rec && "Realloc-free of pointer not tracked by this allocator");
                ENGINE_ASSERT(rec->size == oldSize && "Realloc-free oldSize mismatch vs tracked size");

                const AllocTag tag = rec->tag;
                w->byTag[TagIndex(tag)].reallocCount++;

                ENGINE_ASSERT(w->stats.liveBytes >= oldSize);
                w->stats.liveBytes -= oldSize;

                TaggedStats& ts = w->byTag[TagIndex(tag)];
                ENGINE_ASSERT(ts.liveBytes >= oldSize);
                ts.liveBytes -= oldSize;

                ENGINE_ASSERT(w->live.erase(ptr));
            }

            Free(&w->backing, ptr, oldSize, align);
            return nullptr;
        }

        // Normal realloc (ptr != nullptr, newSize != 0)
        AllocTag tag = AllocTag::Unknown;
        {
            SpinLockGuard g(w->lock);
            w->stats.reallocCount++;

            ENGINE_ASSERT(oldSize != 0 && "Tracking realloc requires oldSize when ptr != nullptr");
            ENGINE_ASSERT(w->liveInit);

            TrackingRecord* rec = w->live.find(ptr);
            ENGINE_ASSERT(rec && "Realloc of pointer not tracked by this allocator");
            ENGINE_ASSERT(rec->size == oldSize && "Realloc oldSize mismatch vs tracked size");

            tag = rec->tag;
            w->byTag[TagIndex(tag)].reallocCount++;
        }

        void* p = Realloc(&w->backing, ptr, oldSize, newSize, align);
        if(!p) return nullptr;

        {
            SpinLockGuard g(w->lock);

            // Update global live bytes
            if(newSize >= oldSize) {
                w->stats.liveBytes += (newSize - oldSize);
                if(w->stats.liveBytes > w->stats.peakBytes)
                    w->stats.peakBytes = w->stats.liveBytes;
            }
            else {
                ENGINE_ASSERT(w->stats.liveBytes >= (oldSize - newSize));
                w->stats.liveBytes -= (oldSize - newSize);
            }

            // Update tag live bytes
            TaggedStats& ts = w->byTag[TagIndex(tag)];
            if(newSize >= oldSize) {
                ts.liveBytes += (newSize - oldSize);
                if(ts.liveBytes > ts.peakBytes)
                    ts.peakBytes = ts.liveBytes;
            }
            else {
                ENGINE_ASSERT(ts.liveBytes >= (oldSize - newSize));
                ts.liveBytes -= (oldSize - newSize);
            }

            // Update live map (ptr may change)
            ENGINE_ASSERT(w->live.erase(ptr));

            TrackingRecord rec{};
            rec.size = newSize;
            rec.threadId = ThreadId(); // thread performing realloc now
            rec.tag = tag;             // preserve original tag
            (void)w->live.insert_or_assign(p, rec);
        }

        return p;
    }

    // ------------------------------------------------------------
    // Wrapper API
    // ------------------------------------------------------------

    void TrackingWrapperInit(TrackingWrapper& w, Allocator* backing, const char* name) {
        ENGINE_ASSERT(backing && backing->alloc && backing->free && backing->realloc);

        // If re-initializing, clean up previous bookkeeping table first.
        if(w.liveInit) {
            w.live.release();
            w.liveInit = false;
        }

        w.stats = {};
        // reset per-tag stats
        for(u32 i = 0; i < (u32)AllocTag::Count; ++i)
            w.byTag[i] = {};

        w.backing = *backing;
        w.name = name ? name : "Tracked";

        w.api.user = &w;
        w.api.alloc = &TAlloc;
        w.api.free = &TFree;
        w.api.realloc = &TRealloc;
        w.api.name = w.name;

        // bookkeeping map uses BACKING allocator, never tracked API
        w.liveInit = w.live.init(&w.backing, 1024);
        ENGINE_ASSERT(w.liveInit);
    }

    void TrackingWrapperShutdown(TrackingWrapper& w) {
        // Caller guarantees no concurrent alloc/free anymore.
        if(w.liveInit) {
            w.live.release();
            w.liveInit = false;
        }
        w.stats = {};
        for(u32 i = 0; i < (u32)AllocTag::Count; ++i)
            w.byTag[i] = {};
    }

    const TrackingStats& TrackingWrapperStats(const TrackingWrapper& w) {
        return w.stats;
    }

    void TrackingWrapperDumpLive(const TrackingWrapper& w) {
        if(!w.liveInit) return;

        const auto& st = w.stats;
        if(st.liveBytes == 0) return;

        ENGINE_LOG_WARN("TrackingWrapperDumpLive(%s): liveBytes=%llu liveAllocs=%llu",
            w.name ? w.name : "Tracked",
            (unsigned long long)st.liveBytes,
            (unsigned long long)w.live.size());

        w.live.for_each([](void* key, TrackingRecord value) {
            ENGINE_LOG_WARN("  live ptr=%p size=%llu tag=%s tid=%u",
                key,
                (unsigned long long)value.size,
                TagName(value.tag),
                (unsigned)value.threadId);
        });
    }

    void TrackingWrapperDumpByTag(const TrackingWrapper& w) {
        ENGINE_LOG_INFO("TrackingWrapperDumpByTag(%s):", w.name ? w.name : "Tracked");
        for(u32 i = 0; i < (u32)AllocTag::Count; ++i) {
            const AllocTag tag = (AllocTag)i;
            const TaggedStats& ts = w.byTag[i];
            if(ts.allocCount == 0 && ts.freeCount == 0 && ts.reallocCount == 0 && ts.liveBytes == 0 && ts.peakBytes == 0)
                continue;

            ENGINE_LOG_INFO("  [%s] live=%llu peak=%llu allocs=%llu frees=%llu reallocs=%llu",
                TagName(tag),
                (unsigned long long)ts.liveBytes,
                (unsigned long long)ts.peakBytes,
                (unsigned long long)ts.allocCount,
                (unsigned long long)ts.freeCount,
                (unsigned long long)ts.reallocCount);
        }
    }

    void TrackingWrapperDumpLiveTopN(const TrackingWrapper& w, u32 topN) {
        if(!w.liveInit || topN == 0) return;

        // fixed small buffer; clamp
        if(topN > 64) topN = 64;

        struct Item { void* ptr; TrackingRecord rec; };
        Item top[64]{};
        u32 count = 0;

        auto consider = [&](void* p, const TrackingRecord& r) {
            // insert into sorted (descending by size)
            u32 pos = 0;
            while(pos < count&& top[pos].rec.size >= r.size) ++pos;

            if(pos >= topN) return;

            if(count < topN) {
                // shift down
                for(u32 i = count; i > pos; --i) top[i] = top[i - 1];
                top[pos] = { p, r };
                ++count;
            }
            else {
                // full: drop last, shift
                for(u32 i = topN - 1; i > pos; --i) top[i] = top[i - 1];
                top[pos] = { p, r };
            }
        };

        {
            // lock during iteration because the map is not thread-safe
            SpinLockGuard g(const_cast<TrackingWrapper&>(w).lock);
            w.live.for_each([&](void* key, TrackingRecord value) {
                consider(key, value);
            });
        }

        ENGINE_LOG_INFO("TrackingWrapperDumpLiveTopN(%s): top %u of %llu live allocs",
            w.name ? w.name : "Tracked",
            (unsigned)topN,
            (unsigned long long)w.live.size());

        for(u32 i = 0; i < count; ++i) {
            ENGINE_LOG_INFO("  #%u ptr=%p size=%llu tag=%s tid=%u",
                (unsigned)(i + 1),
                top[i].ptr,
                (unsigned long long)top[i].rec.size,
                TagName(top[i].rec.tag),
                (unsigned)top[i].rec.threadId);
        }
    }

#endif

}