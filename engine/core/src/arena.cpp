#include <engine_core/arena.h>
#include <engine_core/assert.h>
#include <engine_core/memory.h>
#include <engine_core/heap_allocator.h>
#include <engine_core/bit_util.h>
#include <cstring>

namespace ENGINE {

    static constexpr u64 kArenaBaseAlign = 64;

    bool ArenaInit(Arena& a, Allocator* backing, u64 capacityBytes) {
        if(capacityBytes == 0)
            return false;

        if(!backing) 
            backing = GetHeapAllocator();
        a.backing = backing;
        a.capacity = capacityBytes;
        a.head = 0;
        a.base = static_cast<u8*>(Alloc(backing, capacityBytes, kArenaBaseAlign));
        return a.base != nullptr;
    }

    void ArenaShutdown(Arena& a) {
        if(a.base) {
            Free(a.backing, a.base, a.capacity, kArenaBaseAlign);
        }
        a = {};
    }

#if !defined(NDEBUG)
    static void DebugFill(Arena& a, u64 from, u64 to, u8 value) {
        if(!a.base || to <= from) return;
        std::memset(a.base + from, value, (size_t)(to - from));
    }
#endif

    void ArenaReset(Arena& a) {
#if !defined(NDEBUG)
        DebugFill(a, 0, a.head, 0xDD);
#endif
        a.head = 0;
        a.peak = 0;
    }

    void ArenaRewind(Arena& a, ArenaMark m) {
        ENGINE_ASSERT(m.head <= a.head);
#if !defined(NDEBUG)
        DebugFill(a, m.head, a.head, 0xDD);
#endif
        a.head = m.head;
    }

    ArenaMark ArenaGetMark(const Arena& a) { return ArenaMark{ a.head }; }

    u64 ArenaUsed(const Arena& a) { return a.head; }
    u64 ArenaCapacity(const Arena& a) { return a.capacity; }
    u64 ArenaRemaining(const Arena& a) { return a.capacity - a.head; }
    u64 ArenaPeak(const Arena& a) { return a.peak; }

    void* ArenaAlloc(Arena& a, u64 size, u64 align) {
        ENGINE_ASSERT(a.base != nullptr);
        ENGINE_ASSERT(IsPow2(align));

        const u64 aligned = AlignUp(a.head, align);
        const u64 newHead = aligned + size;
        if(newHead > a.capacity) {
            ENGINE_ASSERT(false && "Arena out of memory");
            return nullptr;
        }

        void* p = a.base + aligned;
        a.head = newHead;
        if(a.head > a.peak)
            a.peak = a.head;
        return p;
    }

    // Allocator interface for arena
    static void* ArenaAllocFunc(Allocator* al, u64 size, u64 align) {
        Arena* a = static_cast<Arena*>(al->user);
        return ArenaAlloc(*a, size, align);
    }

    static void ArenaFreeFunc(Allocator*, void*, u64, u64) {
        // no-op (linear allocator)
    }

    static void* ArenaReallocFunc(Allocator*, void*, u64, u64, u64) {
        // not supported
        return nullptr;
    }

    Allocator MakeArenaAllocator(Arena& a) {
        Allocator out{};
        out.user = &a;
        out.alloc = &ArenaAllocFunc;
        out.free = &ArenaFreeFunc;
        out.realloc = &ArenaReallocFunc;
        out.name = a.name;
        return out;
    }

}