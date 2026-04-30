#ifndef ENGINE_ARENA_H_
#define ENGINE_ARENA_H_

#include <engine_core/memory.h>

/// @file arena.h
/// @ingroup module_engine_core
/// Arena (bump allocator) for fast transient allocations.
///
/// An arena allocates from a single contiguous block using a linear "head" pointer.
/// Individual frees are not supported; memory is reclaimed by:
/// - @ref ENGINE::ArenaReset (reset to empty), or
/// - @ref ENGINE::ArenaRewind (rewind to a previously captured mark).
///
/// **Thread-safety:** Not thread-safe.
/// **Ownership:** The arena owns its backing block allocated from `backing`.
namespace ENGINE {

    /// Linear bump allocator backed by a parent @ref Allocator.
    ///
    /// Typical usage:
    /// - frame scratch allocations
    /// - temporary build buffers (asset import, serialization, etc.)
    /// - short-lived container storage
    ///
    /// **Thread-safety:** Not thread-safe.
    /// **Invariants:**
    /// - `head <= capacity`
    /// - `peak` tracks the maximum observed `head`
    struct Arena {
        /// Parent allocator used to allocate the arena's backing memory block.
        Allocator* backing = nullptr;

        /// Base address of the arena backing block (owned by the arena).
        u8* base = nullptr;

        /// Total size (bytes) of the backing block.
        u64 capacity = 0;

        /// Current bump offset (bytes from @ref base).
        u64 head = 0;

        /// High-water mark of @ref head (bytes).
        u64 peak = 0;

        /// Optional debug name for profiling / diagnostics.
        const char* name = "Arena";
    };

    /// Snapshot of an arena allocation state for rewinding.
    ///
    /// Use @ref ArenaGetMark to capture and @ref ArenaRewind to restore.
    struct ArenaMark { u64 head; };

    /// Initialize an arena by allocating a single contiguous block from a backing allocator.
    ///
    /// @param a Arena to initialize.
    /// @param backing Parent allocator used to allocate the arena memory block. If null, defaults to @ref GetHeapAllocator.
    /// @param capacityBytes Size (bytes) of the arena backing block.
    /// @return True if the backing block was allocated successfully; false on invalid input or allocation failure.
    ///
    /// **Thread-safety:** Not thread-safe.
    /// **Errors:**
    /// - Returns false if `capacityBytes == 0`.
    /// - Returns false if the backing allocation fails.
    bool ArenaInit(Arena& a, Allocator* backing, u64 capacityBytes);

    /// Release the arena's backing block and reset the arena to an empty state.
    ///
    /// @param a Arena to shutdown.
    ///
    /// **Thread-safety:** Not thread-safe.
    /// **Behavior:**
    /// - If the arena owns a backing block (`a.base != nullptr`), it is freed via the backing allocator.
    /// - The arena is then fully reset (`a = {}`).
    void ArenaShutdown(Arena& a);

    /// Reset the arena to empty, keeping the backing memory block.
    ///
    /// @param a Arena to reset.
    ///
    /// **Thread-safety:** Not thread-safe.
    /// **Behavior:**
    /// - Sets `head` to 0 and resets `peak` to 0.
    /// - In Debug builds, overwrites the previously used region with `0xDD` to help catch stale usage.
    ///
    /// **Postcondition:** `ArenaUsed(a) == 0`.
    void ArenaReset(Arena& a);

    /// Capture the current allocation state of the arena.
    ///
    /// @param a Arena to mark.
    /// @return A mark that can later be passed to @ref ArenaRewind.
    ///
    /// **Thread-safety:** Not thread-safe.
    ArenaMark ArenaGetMark(const Arena& a);

    /// Rewind the arena back to a previously captured mark.
    ///
    /// @param a Arena to rewind.
    /// @param m Mark obtained from @ref ArenaGetMark.
    ///
    /// **Thread-safety:** Not thread-safe.
    /// **Preconditions:**
    /// - `m.head <= a.head` (rewind only; cannot advance).
    ///
    /// **Behavior:**
    /// - Sets `head` back to `m.head`.
    /// - In Debug builds, overwrites the rewound region with `0xDD` to help catch stale usage.
    /// - Does not modify `peak` (peak remains the high-water mark across rewinds).
    ///
    /// @warning Rewinding invalidates any pointers returned by allocations performed after the mark.
    void ArenaRewind(Arena& a, ArenaMark m);

    /// Get the number of bytes currently used in the arena.
    ///
    /// @param a Arena.
    /// @return Bytes used.
    u64 ArenaUsed(const Arena& a);

    /// Get the total capacity of the arena (bytes).
    ///
    /// @param a Arena.
    /// @return Total capacity in bytes.
    u64 ArenaCapacity(const Arena& a);

    /// Get remaining bytes available before the arena is exhausted.
    ///
    /// @param a Arena.
    /// @return Remaining bytes.
    u64 ArenaRemaining(const Arena& a);

    /// Get the peak (maximum) number of bytes ever used by the arena since the last reset/init.
    ///
    /// @param a Arena.
    /// @return Peak used bytes.
    u64 ArenaPeak(const Arena& a);

    /// Allocate memory from the arena.
    ///
    /// @param a Arena to allocate from (must be initialized).
    /// @param size Size of the allocation in bytes.
    /// @param align Alignment in bytes (must be a power of two). Default is 16.
    /// @return Pointer to aligned memory. Returns nullptr on OOM (and triggers an assert in Debug).
    ///
    /// **Thread-safety:** Not thread-safe.
    /// **Preconditions:**
    /// - `a.base != nullptr` (arena initialized)
    /// - `align` is a power of two
    ///
    /// **Errors:**
    /// - If the arena is out of memory, triggers an assertion in Debug builds.
    ///   In builds where assertions are disabled, the function returns nullptr.
    void* ArenaAlloc(Arena& a, u64 size, u64 align = 16);

    /// Create an @ref Allocator interface that allocates from this arena.
    ///
    /// This allows arena allocations through the generic allocator API.
    ///
    /// @param a Arena used as the backing storage for the returned allocator.
    /// @return An allocator that forwards allocations to @ref ArenaAlloc.
    ///
    /// **Thread-safety:** Not thread-safe (same as the underlying arena).
    Allocator MakeArenaAllocator(Arena& a);

    /// Allocate `count` instances of `T` from the arena with natural alignment.
    ///
    /// @tparam T Element type.
    /// @param a Arena to allocate from.
    /// @param count Number of elements to allocate.
    /// @return Pointer to `T[count]` storage, or nullptr on failure.
    ///
    /// **Thread-safety:** Not thread-safe.
    template<typename T>
    T* ArenaAllocT(Arena& a, u64 count = 1) {
        return static_cast<T*>(ArenaAlloc(a, sizeof(T) * count, alignof(T)));
    }

    /// RAII helper that rewinds an arena to its previous mark when leaving scope.
    ///
    /// Typical usage:
    /// @code
    /// void Foo(Arena& a) {
    ///     ArenaScope scope(a);
    ///     auto* tmp = ArenaAllocT<u32>(a, 1024);
    ///     // ... use tmp ...
    /// } // rewinds automatically here
    /// @endcode
    ///
    /// **Thread-safety:** Not thread-safe.
    struct ArenaScope {
        Arena& a;
        ArenaMark m;

        /// Capture the current mark of the arena.
        explicit ArenaScope(Arena& arena) : a(arena), m(ArenaGetMark(arena)) {}

        /// Rewind the arena back to the captured mark.
        ~ArenaScope() { ArenaRewind(a, m); }

        ArenaScope(const ArenaScope&) = delete;
        ArenaScope& operator=(const ArenaScope&) = delete;
    };

}

#endif