#ifndef ENGINE_POOL_ALLOCATOR_H_
#define ENGINE_POOL_ALLOCATOR_H_

#include <engine_core/memory.h>

/// @file pool_allocator.h
/// @ingroup module_engine_core
/// Fixed-size block pool allocator.
///
/// A pool allocator manages a fixed number of equal-sized blocks.
/// Allocations are O(1) and frees are O(1), making pools ideal for:
/// - frequently allocated small objects (components, handles, nodes)
/// - predictable memory usage
/// - minimizing fragmentation
///
/// **Thread-safety:** Not thread-safe.
/// **Ownership:** Pool owns its backing storage allocated from `backing`.

namespace ENGINE {

    /// Fixed-capacity pool of equal-sized blocks.
    ///
    /// The pool maintains a singly-linked freelist stored inside the free blocks themselves.
    ///
    /// **Thread-safety:** Not thread-safe.
    /// **Invariants (conceptual):**
    /// - `blockCount` blocks exist in `[base, base+bytes)`.
    /// - `freeList` points to the first free block (or null if full).
    /// - Returned pointers are aligned to `blockAlign`.
    struct Pool {
        /// Parent allocator used to allocate the pool backing memory.
        Allocator* backing = nullptr;

        /// Base address of the pool backing block (owned by the pool).
        u8* base = nullptr;

        /// Total bytes reserved for pool backing storage.
        u64 bytes = 0;

        /// Block stride in bytes (>= payload), includes any padding required for alignment/freelist metadata.
        u64 blockSize = 0;

        /// Alignment for returned pointers (power of two).
        u64 blockAlign = 0;

        /// Total number of blocks in the pool.
        u64 blockCount = 0;

        /// Maximum supported request size in bytes (strict).
        ///
        /// Requests larger than this are not supported by this pool.
        u64 payloadSize = 0;

        /// Singly-linked list of free blocks (nodes stored inside blocks).
        void* freeList = nullptr;

        /// Number of currently allocated (live) blocks.
        u64 liveCount = 0;

        /// Optional debug name for profiling / diagnostics.
        const char* name = "Pool";

#if !defined(NDEBUG)
        /// Debug bitset: 1 = allocated, 0 = free.
        ///
        /// Used to detect double frees / invalid frees / corruption (implementation-dependent).
        u64* debugAllocBits = nullptr;

        /// Number of 64-bit words in @ref debugAllocBits.
        u64 debugBitWords = 0;
#endif
    };

    /// Initialize a fixed-capacity pool of equal-sized blocks.
    ///
    /// @param p Pool to initialize (overwritten/reset on entry).
    /// @param backing Parent allocator used to allocate backing storage. If null, defaults to the engine default allocator.
    /// @param blockSize Maximum supported allocation request size in bytes (strict).
    /// @param blockCount Number of blocks in the pool.
    /// @param align Alignment for returned pointers in bytes (power of two). If 0, defaults to 16 (then clamped to at least `alignof(void*)`).
    /// @return True on success; false on invalid parameters or allocation failure.
    ///
    /// **Thread-safety:** Not thread-safe.
    ///
    /// **Behavior:**
    /// - The pool manages `blockCount` blocks.
    /// - Each block is at least large enough to store the pool's freelist pointer.
    /// - Requests larger than `blockSize` are not supported by this pool (strict).
    /// - Returned pointers are aligned to `align`.
    ///
    /// **Errors:**
    /// - Returns false if `blockSize == 0` or `blockCount == 0`.
    /// - Returns false if `align` is not a power of two.
    /// - Returns false if backing allocations fail (including debug tracking allocation in Debug builds).
    bool PoolInit(Pool& p, Allocator* backing, u64 blockSize, u64 blockCount, u64 align = 16);

    /// Shutdown the pool and release its backing storage.
    ///
    /// @param p Pool to shutdown.
    ///
    /// **Thread-safety:** Not thread-safe.
    ///
    /// **Debug behavior:**
    /// - Asserts that `liveCount == 0` to catch leaks / missing frees.
    /// - Releases the debug allocation bitset used for validation.
    ///
    /// **Postcondition:** Pool is fully reset (`p = {}`) and owns no memory.
    void PoolShutdown(Pool& p);

    /// Get the number of currently allocated (live) blocks.
    ///
    /// @param p Pool.
    /// @return Count of live allocations.
    ///
    /// **Thread-safety:** Not thread-safe.
    u64 PoolLiveCount(const Pool& p);

    /// Create an @ref Allocator interface backed by this pool.
    ///
    /// The returned allocator enforces the pool's fixed-size semantics:
    /// - Allocation requests must satisfy `size <= payloadSize` (strict).
    /// - Allocation alignment must satisfy `align <= blockAlign`.
    /// - If the pool is out of blocks, allocation returns nullptr.
    /// - Realloc is not supported and always returns nullptr.
    ///
    /// **Thread-safety:** Not thread-safe.
    ///
    /// @param p Pool used as backing storage for the returned allocator.
    /// @return Allocator that allocates fixed-size blocks from this pool.
    Allocator MakePoolAllocator(Pool& p);

    /// Allocate and value-initialize a `T` from an allocator.
    ///
    /// Intended usage with a pool-backed allocator returned by @ref MakePoolAllocator.
    ///
    /// @tparam T Type to allocate/construct.
    /// @param a Allocator to allocate from.
    /// @return Pointer to newly constructed object, or nullptr on allocation failure.
    template<typename T>
    T* PoolNew(Allocator* a) {
        void* mem = Alloc(a, sizeof(T), alignof(T));
        return mem ? new (mem) T{} : nullptr;
    }

    /// Destroy a `T` and free its memory back to an allocator.
    ///
    /// @warning When used with a pool-backed allocator, `p` must have been allocated from the same pool allocator.
    ///          Debug builds validate ownership and will assert on invalid frees.
    ///
    /// @tparam T Type to destroy/free.
    /// @param a Allocator to free to.
    /// @param p Pointer to object to delete (may be null).
    template<typename T>
    void PoolDelete(Allocator* a, T* p) {
        if(!p) return;
        p->~T();
        Free(a, p, sizeof(T), alignof(T));
    }

} // namespace ENGINE

#endif