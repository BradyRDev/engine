#include <engine_core/pool_allocator.h>
#include <engine_core/assert.h>
#include <engine_core/bit_util.h>

#include <cstring>

namespace ENGINE {

    static inline u64 MaxU64(u64 a, u64 b) { return (a > b) ? a : b; }

    // A free block stores the "next" pointer in its first bytes.
    struct FreeNode { FreeNode* next; };

    static bool PtrInPool(const Pool& p, const void* ptr) {
        if(!p.base || p.bytes == 0 || !ptr) return false;
        const u8* b = p.base;
        const u8* e = p.base + p.bytes;
        const u8* x = (const u8*)ptr;
        return (x >= b) && (x < e);
    }

    static bool PtrIsBlockStart(const Pool& p, const void* ptr) {
        ENGINE_ASSERT(p.base && p.blockSize);
        ENGINE_ASSERT(PtrInPool(p, ptr));
        const u64 off = (u64)((const u8*)ptr - p.base);
        return (off % p.blockSize) == 0;
    }

    bool PoolInit(Pool& p, Allocator* backing, u64 blockSize, u64 blockCount, u64 align) {
        p = {};

        if(blockSize == 0 || blockCount == 0)
            return false;

        if(align == 0) align = 16;
        align = MaxU64(align, (u64)alignof(void*));

        if(!IsPow2(align))
            return false;

        // Make sure blocks can hold the freelist pointer.
        const u64 minBlock = (u64)sizeof(FreeNode);
        const u64 payload = (blockSize < minBlock) ? minBlock : blockSize;

        // Stride must be aligned so each block start satisfies alignment.
        const u64 stride = AlignUp(payload, align);

        const u64 totalBytes = stride * blockCount;

        if(!backing)
            backing = GetDefaultAllocator();

        u8* mem = (u8*)Alloc(backing, totalBytes, align);
        if(!mem)
            return false;

        p.backing = backing;
        p.base = mem;
        p.bytes = totalBytes;
        p.blockAlign = align;
        p.blockCount = blockCount;
        p.payloadSize = payload;
        p.blockSize = stride;        // STRIDE between blocks
        p.freeList = nullptr;
        p.liveCount = 0;

        // Build free list (push all blocks)
        for(u64 i = 0; i < blockCount; ++i) {
            u8* block = p.base + i * p.blockSize;
            auto* node = (FreeNode*)block;
            node->next = (FreeNode*)p.freeList;
            p.freeList = node;
        }

#if !defined(NDEBUG)
        p.debugBitWords = (blockCount + 63) / 64;
        const u64 bitBytes = p.debugBitWords * sizeof(u64);

        p.debugAllocBits = (u64*)Alloc(backing, bitBytes, alignof(u64));
        if(!p.debugAllocBits) {
            Free(backing, mem, totalBytes, align);
            p = {};
            return false;
        }
        std::memset(p.debugAllocBits, 0, (size_t)bitBytes);
#endif

        return true;
    }

    void PoolShutdown(Pool& p) {
#if !defined(NDEBUG)
        ENGINE_ASSERT(p.liveCount == 0 && "PoolShutdown: live allocations remain (leak / missing frees)");
#endif

#if !defined(NDEBUG)
        if(p.debugAllocBits) {
            const u64 bitBytes = p.debugBitWords * sizeof(u64);
            Free(p.backing, p.debugAllocBits, bitBytes, alignof(u64));
            p.debugAllocBits = nullptr;
            p.debugBitWords = 0;
        }
#endif

        if(p.base) {
            Free(p.backing, p.base, p.bytes, p.blockAlign);
        }
        p = {};
    }

    u64 PoolLiveCount(const Pool& p) {
        return p.liveCount;
    }

#if !defined(NDEBUG)
    static inline u64 BitWordIndex(u64 bit) { return bit >> 6; } // /64

    static inline u64 BitMask(u64 bit) { return 1ull << (bit & 63); }

    static bool DebugBitTest(const Pool& p, u64 idx) {
        return (p.debugAllocBits[BitWordIndex(idx)] & BitMask(idx)) != 0;
    }

    static void DebugBitSet(Pool& p, u64 idx) {
        p.debugAllocBits[BitWordIndex(idx)] |= BitMask(idx);
    }

    static void DebugBitClear(Pool& p, u64 idx) {
        p.debugAllocBits[BitWordIndex(idx)] &= ~BitMask(idx);
    }
#endif

    static u64 BlockIndexFromPtr(const Pool& p, const void* ptr) {
        ENGINE_ASSERT(p.base && p.blockSize);
        ENGINE_ASSERT(PtrInPool(p, ptr));
        const u64 off = (u64)((const u8*)ptr - p.base);
        return off / p.blockSize;
    }

    // ---- Allocator interface ----

    static void* PoolAllocFunc(Allocator* a, u64 size, u64 align) {
        Pool* p = (Pool*)a->user;
        ENGINE_ASSERT(p);

        // Defensive: pool must be initialized
        if(!p->base || p->blockCount == 0)
            return nullptr;

        if(size == 0)
            size = 1;

        // Harden align in ALL builds
        if(align == 0) align = (u64)alignof(void*);
        if(!IsPow2(align))
            return nullptr;

#if !defined(NDEBUG)
        ENGINE_ASSERT(IsPow2(align));
#endif

        // STRICT: only allow requests up to payloadSize (not stride)
        if(size > p->payloadSize)
            return nullptr;

        if(align > p->blockAlign)
            return nullptr;

        if(!p->freeList)
            return nullptr; // out of blocks

        auto* node = (FreeNode*)p->freeList;
        p->freeList = node->next;

        ++p->liveCount;

#if !defined(NDEBUG)
        ENGINE_ASSERT(p->debugAllocBits && "Pool debug bitset missing");
        const u64 idx = BlockIndexFromPtr(*p, node);
        ENGINE_ASSERT(idx < p->blockCount && "Pool pointer produced invalid block index");

        ENGINE_ASSERT(!DebugBitTest(*p, idx) && "Pool freelist corruption: allocating already-allocated block");
        DebugBitSet(*p, idx);
#endif

        return (void*)node;
    }

    static void PoolFreeFunc(Allocator* a, void* ptr, u64 size, u64 align) {
        Pool* p = (Pool*)a->user;
        ENGINE_ASSERT(p);

        if(!ptr)
            return;

        // Harden align in ALL builds
        if(align == 0) align = (u64)alignof(void*);
        if(!IsPow2(align))
            return; // or ENGINE_ASSERT(false) if you prefer to catch hard

#if !defined(NDEBUG)
        ENGINE_ASSERT(IsPow2(align));

        ENGINE_ASSERT(PtrInPool(*p, ptr) && "Pointer not from this pool");
        ENGINE_ASSERT(PtrIsBlockStart(*p, ptr) && "Pointer not aligned to pool block start");
        ENGINE_ASSERT(align <= p->blockAlign && "Free align mismatch (larger than pool align)");

        // Helpful debug: catch freeing with impossible size for this pool
        ENGINE_ASSERT(size <= p->payloadSize && "Free size exceeds pool payloadSize");

        ENGINE_ASSERT(p->debugAllocBits && "Pool debug bitset missing");
        const u64 idx = BlockIndexFromPtr(*p, ptr);
        ENGINE_ASSERT(idx < p->blockCount && "Pool pointer produced invalid block index");

        ENGINE_ASSERT(DebugBitTest(*p, idx) && "Pool double-free or invalid free detected");
        DebugBitClear(*p, idx);
#else
        (void)size; (void)align;
#endif

        auto* node = (FreeNode*)ptr;
        node->next = (FreeNode*)p->freeList;
        p->freeList = node;

        ENGINE_ASSERT(p->liveCount > 0);
        --p->liveCount;
    }

    Allocator MakePoolAllocator(Pool& p) {
        Allocator out{};
        out.user = &p;
        out.alloc = &PoolAllocFunc;
        out.free = &PoolFreeFunc;
        out.realloc = nullptr;
        out.name = p.name ? p.name : "Pool";
        return out;
    }

}