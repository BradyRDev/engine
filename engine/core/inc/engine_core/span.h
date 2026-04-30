#ifndef ENGINE_SPAN_H_
#define ENGINE_SPAN_H_

#include <engine_core/types.h>
#include <engine_core/assert.h>

/// @file span.h
/// @ingroup module_engine_core
/// Non-owning view over a contiguous range of elements.
///
/// @ref ENGINE::Span is a lightweight `(pointer, length)` pair representing
/// a contiguous block of elements.
///
/// **Ownership:** Does NOT own memory.
/// **Thread-safety:** Safe to copy as a value; underlying memory must be
/// valid and synchronized by the caller.
/// **Lifetime:** The referenced memory must outlive the Span.
///
/// Typical usage:
/// - Passing array data without copying
/// - Read-only or mutable views into container storage
/// - API boundaries that should not imply ownership
namespace ENGINE {

    /// Non-owning view over a contiguous range of elements.
    ///
    /// @tparam T Element type.
    ///
    /// **Invariants:**
    /// - If `ptr == nullptr`, then `len` should be 0.
    /// - Elements are stored contiguously in memory.
    ///
    /// @warning Span does not manage memory. Do not store it beyond the lifetime
    /// of the underlying storage.
    template<typename T>
    struct Span {
        /// Pointer to first element (may be null if empty).
        T* ptr = nullptr;

        /// Number of elements in the span.
        u64 len = 0;

        /// Get pointer to the first element.
        T* data() { return ptr; }

        /// Get pointer to the first element (const).
        const T* data() const { return ptr; }

        /// Number of elements in the span.
        u64 size() const { return len; }

        /// True if span contains no elements.
        bool empty() const { return len == 0; }

        /// Element access with bounds check in Debug builds.
        ///
        /// **Debug:** Asserts `i < size()`.
        T& operator[](u64 i) {
            ENGINE_ASSERT(i < len);
            return ptr[i];
        }

        /// Element access with bounds check in Debug builds (const).
        const T& operator[](u64 i) const {
            ENGINE_ASSERT(i < len);
            return ptr[i];
        }

        /// Begin pointer for range-for iteration.
        T* begin() { return ptr; }

        /// End pointer for range-for iteration.
        T* end() { return ptr + len; }

        /// Begin pointer for range-for iteration (const).
        const T* begin() const { return ptr; }

        /// End pointer for range-for iteration (const).
        const T* end() const { return ptr + len; }
    };

    /// Create a mutable span from pointer and length.
    ///
    /// @param p Pointer to first element.
    /// @param n Number of elements.
    /// @return Span<T> covering `[p, p+n)`.
    ///
    /// @warning Caller must ensure memory remains valid.
    template<typename T>
    Span<T> MakeSpan(T* p, u64 n) { return Span<T>{ p, n }; }

    /// Create a read-only span from pointer and length.
    ///
    /// @param p Pointer to first element.
    /// @param n Number of elements.
    /// @return Span<const T> covering `[p, p+n)`.
    ///
    /// @warning Caller must ensure memory remains valid.
    template<typename T>
    Span<const T> MakeSpan(const T* p, u64 n) { return Span<const T>{ p, n }; }

} // namespace ENGINE

#endif