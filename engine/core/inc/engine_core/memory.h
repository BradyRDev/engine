#ifndef ENGINE_MEMORY_H_
#define ENGINE_MEMORY_H_

#include <engine_core/types.h>

/// @file memory.h
/// @ingroup module_engine_core
/// Allocator interface and memory utilities.
///
/// This header defines the engine’s allocation API:
/// - a small function-pointer based @ref ENGINE::Allocator interface
/// - global memory system lifecycle entry points
/// - engine-wide default allocator selection
/// - convenience wrappers and typed helpers
///
/// **Thread-safety:** The allocator interface itself is thread-agnostic.
/// Individual allocator implementations may or may not be thread-safe; callers must follow
/// the thread-safety rules documented by the specific allocator instance they use.
namespace ENGINE {

	struct Allocator;

	/// Allocation function signature for an @ref Allocator.
	///
	/// @param a Allocator instance (may hold implementation state in `a->user`).
	/// @param size Number of bytes to allocate.
	/// @param align Alignment in bytes (power of two).
	/// @return Pointer to allocated memory, or nullptr on failure.
	using AllocFunc = void* (*)(Allocator*, u64 size, u64 align);

	/// Free function signature for an @ref Allocator.
	///
	/// @param a Allocator instance.
	/// @param ptr Pointer previously returned by the same allocator (may be null).
	/// @param size Size of allocation in bytes (allocator-specific; some allocators may ignore).
	/// @param align Alignment in bytes used for the allocation (allocator-specific; some allocators may ignore).
	using FreeFunc = void (*)(Allocator*, void* ptr, u64 size, u64 align);

	/// Reallocation function signature for an @ref Allocator.
	///
	/// @param a Allocator instance.
	/// @param ptr Pointer previously allocated by the same allocator (may be null to behave like Alloc).
	/// @param oldSize Previous size in bytes.
	/// @param newSize New size in bytes.
	/// @param align Alignment in bytes (power of two).
	/// @return Pointer to reallocated memory, or nullptr on failure.
	///
	/// @note Some allocators do not support realloc and may always return nullptr.
	using ReallocFunc = void* (*)(Allocator*, void* ptr, u64 oldSize, u64 newSize, u64 align);

	/// Generic allocator interface used across the engine.
	///
	/// Implementations store internal state in @ref user and provide function pointers for allocation.
	///
	/// **Ownership:** Memory returned by an allocator must be freed through the same allocator instance
	/// (unless otherwise documented).
	struct Allocator {
		/// Implementation-defined user pointer (allocator state).
		void* user = nullptr;

		/// Allocate function.
		AllocFunc alloc = nullptr;

		/// Free function.
		FreeFunc free = nullptr;

		/// Realloc function (optional; may be null or unsupported).
		ReallocFunc realloc = nullptr;

		/// Debug name for diagnostics/profiling.
		const char* name = "Allocator";
	};

	// ------------------------------------------------------------
	// Global memory system lifecycle
	// ------------------------------------------------------------

#if !defined(NDEBUG)
	struct TrackingStats;
	struct TrackingWrapper;

	const TrackingStats* MemoryGetTrackingStats();          // nullptr if not enabled
	const TrackingWrapper* MemoryGetTrackingWrapper();      // nullptr if not enabled
	void MemoryDumpTrackingLive();
#endif

	/// Initialize the global memory subsystem and set the default allocator.
	///
	/// @param defaultAlloc Default allocator to use engine-wide.
	/// Must remain valid until MemoryShutdown().
	///
	/// **Thread-safety:** Call during single-threaded startup.
	void MemoryInit(Allocator* defaultAlloc);

	/// Shutdown the global memory subsystem.
	///
	/// Call once at engine shutdown after all allocations that depend on global memory tracking
	/// have been released.
	///
	/// **Thread-safety:** Call during single-threaded shutdown.
	void MemoryShutdown();

	// ------------------------------------------------------------
	// Default allocator
	// ------------------------------------------------------------

	/// Get the engine-wide default allocator.
	///
	/// By convention:
	/// - Debug builds: tracked heap (or debug allocator)
	/// - Release builds: standard heap
	///
	/// @return Pointer to the current default allocator.
	///
	/// **Thread-safety:** Retrieving the pointer is typically safe; changing it is configuration-time.
	Allocator* GetDefaultAllocator();

	/// Set the engine-wide default allocator.
	///
	/// @param a New default allocator (must remain valid for the duration it is used).
	///
	/// **Thread-safety:** Set during startup/configuration before concurrent use.
	void SetDefaultAllocator(Allocator* a);

	// ------------------------------------------------------------
	// Convenience wrappers (explicit allocator)
	// ------------------------------------------------------------

	/// Allocate memory through the given allocator.
	///
	/// @param a Allocator to allocate from (must not be null).
	/// @param size Allocation size in bytes.
	/// @param align Alignment in bytes (must be a power of two).
	/// @return Pointer to allocated memory, or nullptr if:
	/// - `a` is null,
	/// - `a->alloc` is null,
	/// - or the underlying allocator fails.
	///
	/// **Thread-safety:** Depends on the allocator implementation.
	/// **Debug:** Asserts that `align` is a power of two.
	void* Alloc(Allocator* a, u64 size, u64 align = 16);

	/// Free memory through the given allocator.
	///
	/// @param a Allocator that produced the allocation (must not be null).
	/// @param ptr Pointer to free (may be null).
	/// @param size Allocation size in bytes (allocator-specific; may be ignored).
	/// @param align Allocation alignment in bytes (must be a power of two).
	///
	/// If `a` is null or `a->free` is null, this function does nothing.
	///
	/// **Thread-safety:** Depends on the allocator implementation.
	/// **Debug:** Asserts that `align` is a power of two.
	///
	/// @warning `ptr` must have been allocated by the same allocator instance (unless documented otherwise).
	void  Free(Allocator* a, void* ptr, u64 size = 0, u64 align = 16);

	/// Reallocate memory through the given allocator.
	///
	/// @param a Allocator to reallocate with (must not be null).
	/// @param ptr Existing pointer (may be null to behave like Alloc, depending on allocator).
	/// @param oldSize Previous size in bytes.
	/// @param newSize New size in bytes.
	/// @param align Alignment in bytes (must be a power of two).
	/// @return Pointer to reallocated memory, or nullptr if:
	/// - `a` is null,
	/// - `a->realloc` is null (realloc unsupported),
	/// - or the underlying allocator fails.
	///
	/// **Thread-safety:** Depends on the allocator implementation.
	/// **Debug:** Asserts that `align` is a power of two.
	void* Realloc(Allocator* a, void* ptr, u64 oldSize, u64 newSize, u64 align = 16);

	// ------------------------------------------------------------
	// Convenience wrappers (default allocator)
	// ------------------------------------------------------------

	/// Allocate memory through the current default allocator.
	void* Alloc(u64 size, u64 align = 16);

	/// Free memory through the current default allocator.
	void  Free(void* ptr, u64 size = 0, u64 align = 16);

	/// Reallocate memory through the current default allocator.
	void* Realloc(void* ptr, u64 oldSize, u64 newSize, u64 align = 16);

	// ------------------------------------------------------------
	// Typed helpers
	// ------------------------------------------------------------

	/// Allocate `count` instances of `T` through the given allocator.
	///
	/// @tparam T Element type.
	/// @param a Allocator to allocate from.
	/// @param count Number of elements.
	/// @return Pointer to `T[count]` storage, or nullptr on failure.
	template<typename T>
	T* AllocT(Allocator* a, u64 count = 1) {
		return static_cast<T*>(Alloc(a, sizeof(T) * count, alignof(T)));
	}

	/// Allocate `count` instances of `T` through the default allocator.
	template<typename T>
	T* AllocT(u64 count = 1) {
		return static_cast<T*>(Alloc(sizeof(T) * count, alignof(T)));
	}

	template<typename T>
	T* AllocT(Allocator* a, u64 count, u64 alignOverride) {
		return static_cast<T*>(Alloc(a, sizeof(T) * count, alignOverride));
	}

	template<typename T>
	T* AllocT(u64 count, u64 alignOverride) {
		return static_cast<T*>(Alloc(sizeof(T) * count, alignOverride));
	}

	/// Free `count` instances of `T` through the given allocator.
	///
	/// @tparam T Element type.
	/// @param a Allocator that produced the allocation.
	/// @param ptr Pointer to free (may be null).
	/// @param count Number of elements originally allocated.
	template<typename T>
	void FreeT(Allocator* a, T* ptr, u64 count = 1) {
		Free(a, ptr, sizeof(T) * count, alignof(T));
	}

	/// Free `count` instances of `T` through the default allocator.
	template<typename T>
	void FreeT(T* ptr, u64 count = 1) {
		Free(ptr, sizeof(T) * count, alignof(T));
	}
}

#endif