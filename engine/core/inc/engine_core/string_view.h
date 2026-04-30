#ifndef ENGINE_STRING_VIEW_H_
#define ENGINE_STRING_VIEW_H_

#include <engine_core/types.h>
#include <engine_core/assert.h>

/// @file string_view.h
/// @ingroup module_engine_core
/// Non-owning view into a character buffer.
///
/// @ref ENGINE::StringView does **not** own memory. It is a `(pointer, length)` pair:
/// - `data` may be null only when `size == 0`
/// - `size` is the number of bytes/characters in the view (not including a null terminator)
///
/// **Lifetime:** The referenced memory must outlive the StringView.
/// **Thread-safety:** Safe to copy and pass between threads as a value, but the underlying data must be
/// valid and properly synchronized by the caller.
namespace ENGINE {

    /// Non-owning view into a character buffer.
    ///
    /// This type is intended for:
    /// - passing substrings without allocation
    /// - avoiding temporary `String` allocations
    /// - interoperating with null-terminated C strings via @ref SV
    ///
    /// @note The view is not guaranteed to be null-terminated.
    /// @warning The view does not own memory. Do not store a StringView beyond the lifetime of its source buffer.
    struct StringView {
        /// Pointer to the first character (may be null if @ref size is zero).
        const char* data = nullptr;

        /// Number of characters in the view.
        u64 size = 0;

        /// Construct an empty view.
        constexpr StringView() = default;

        /// Construct a view from a pointer and explicit length.
        ///
        /// @param s Pointer to buffer (may be null only if `n == 0`).
        /// @param n Number of characters.
        constexpr StringView(const char* s, u64 n) : data(s), size(n) {}

        /// True if the view has zero length.
        bool empty() const { return size == 0; }

        /// Begin pointer for range-for iteration.
        const char* begin() const { return data; }

        /// End pointer for range-for iteration.
        const char* end() const { return data + size; }

        /// Index into the view.
        ///
        /// @param i Index in `[0, size)`.
        /// @return Character at index.
        ///
        /// **Debug:** Asserts `i < size`.
        char operator[](u64 i) const {
            ENGINE_ASSERT(i < size);
            return data[i];
        }
    };

    /// Compute the length of a null-terminated C string.
    ///
    /// Provided to avoid including `<cstring>` everywhere.
    ///
    /// @param s Null-terminated C string (must not be null).
    /// @return Length in characters (not including the null terminator).
    u64 CStringLen(const char* s);

    /// Create a @ref StringView from a null-terminated C string.
    ///
    /// @param s Null-terminated string pointer (may be null).
    /// @return View covering the characters up to but not including the null terminator.
    ///
    /// @note This performs a length scan via @ref CStringLen.
    inline StringView SV(const char* s) {
        return s ? StringView{ s, CStringLen(s) } : StringView{};
    }

    /// Compare two string views for exact equality.
    ///
    /// @param a First view.
    /// @param b Second view.
    /// @return True if both length and contents match.
    bool SV_Equals(StringView a, StringView b);

    /// Check whether `a` starts with `prefix`.
    ///
    /// @param a Full string view.
    /// @param prefix Prefix to match.
    /// @return True if `a` begins with `prefix`.
    bool SV_StartsWith(StringView a, StringView prefix);

    /// Check whether `a` ends with `suffix`.
    ///
    /// @param a Full string view.
    /// @param suffix Suffix to match.
    /// @return True if `a` ends with `suffix`.
    bool SV_EndsWith(StringView a, StringView suffix);

} // namespace ENGINE

#endif