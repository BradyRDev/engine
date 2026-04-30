#include <engine_core/heap_allocator.h>
#include <engine_core/bit_util.h>
#include <engine_core/assert.h>


#if defined(_MSC_VER)
#include <malloc.h> // _aligned_malloc/_aligned_free/_aligned_realloc
#else
#include <stdlib.h> // posix_memalign
#endif

namespace ENGINE {

    static void* HeapAllocAligned(u64 size, u64 align) {
        if(size == 0) size = 1;

        // Align must be at least pointer alignment.
        if(align < (u64)alignof(void*)) align = (u64)alignof(void*);

        // Optional: engine convention (uncomment if you want 16-byte default minimum)
        // if(align < 16) align = 16;

        if(!IsPow2(align)) return nullptr;

        // Guard size_t casts (important if you ever build 32-bit or get huge sizes)
        if(sizeof(size_t) < sizeof(u64)) {
            const u64 max = (u64)SIZE_MAX;
            if(size > max || align > max) return nullptr;
        }

#if defined(_MSC_VER)
        return _aligned_malloc((size_t)size, (size_t)align);
#else
        void* p = nullptr;
        if(posix_memalign(&p, (size_t)align, (size_t)size) != 0) return nullptr;
        return p;
#endif
    }

    static void HeapFreeAligned(void* p) {
#if defined(_MSC_VER)
        _aligned_free(p);
#else
        std::free(p);
#endif
    }

    static void* HeapAllocFunc(Allocator*, u64 size, u64 align) {
        return HeapAllocAligned(size, align);
    }

    static void HeapFreeFunc(Allocator*, void* ptr, u64, u64) {
        HeapFreeAligned(ptr);
    }

    static void* HeapReallocFunc(Allocator*, void* ptr, u64 oldSize, u64 newSize, u64 align) {
        if(!ptr) return HeapAllocAligned(newSize, align);

        if(newSize == 0) newSize = 1;

#if defined(_MSC_VER)
        return _aligned_realloc(ptr, (size_t)newSize, (size_t)align);
#else
        void* n = HeapAllocAligned(newSize, align);
        if(!n) return nullptr;

        const u64 toCopy = (oldSize < newSize) ? oldSize : newSize;
        if(toCopy)
            std::memcpy(n, ptr, (size_t)toCopy);

        HeapFreeAligned(ptr);
        return n;
#endif
    }

    static Allocator g_heap = {
        nullptr,
        &HeapAllocFunc,
        &HeapFreeFunc,
        &HeapReallocFunc,
        "Heap"
    };

    Allocator* GetHeapAllocator() {
        return &g_heap;
    }

}