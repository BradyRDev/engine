#ifndef CORE_STRING_H_
#define CORE_STRING_H_

#include <core/types.h>
#include <core/memory.h>
#include <core/assert.h>
#include <core/string_view.h>

#include <utility>

/// @file string.h
/// @ingroup module_engine_core
/// Owning dynamic string backed by an engine allocator.
///
/// @ref ENGINE::String owns a heap buffer allocated from an @ref ENGINE::Allocator.
/// The string is always maintained as a valid null-terminated C string (`c_str()`).
///
/// **Ownership:** Owns its buffer.
/// **Thread-safety:** Not thread-safe (like most mutable containers).
/// **Move-only:** Copy is disabled; move transfers ownership.
///
/// @note `capacity()` is the usable character capacity **excluding** space for the null terminator.
/// The allocated buffer typically has room for `capacity() + 1` characters.
namespace Container {

    /// Owning, null-terminated dynamic string.
    ///
    /// This type is intended for engine-facing string storage where allocator control matters.
    ///
    /// **Invariants:**
    /// - If `m_data != nullptr`, then `m_data[m_size] == '\0'`.
    /// - `m_size` is the number of characters excluding the null terminator.
    /// - `m_capacity` is the maximum storable character count excluding the null terminator.
    /// **Failure model:** Allocation/reallocation failures trigger assertions in Debug builds.
    class String {
    public:
        /// Construct an empty string using the default allocator (selected on first allocation).
        String() = default;

        /// Construct an empty string using a specific allocator.
        /// @param alloc Allocator used for future allocations. If null, defaults to the engine default allocator.
        explicit String(Memory::Allocator* alloc) : m_alloc(alloc ? alloc : Memory::GetDefaultAllocator()) {}

        /// Construct a string using a specific allocator and assign initial contents.
        ///
        /// @param alloc Allocator used for allocations. If null, defaults to the engine default allocator.
        /// @param sv Initial contents (not required to be null-terminated).
        String(Memory::Allocator* alloc, StringView sv) : m_alloc(alloc ? alloc : Memory::GetDefaultAllocator()) {
            this->assign(sv);
        }

        /// Construct a string using the engine default allocator and assign initial contents.
        ///
        /// @param sv Initial contents (not required to be null-terminated).
        explicit String(StringView sv) : m_alloc(Memory::GetDefaultAllocator()) {
            this->assign(sv);
        }

        /// Destroy the string and release its buffer.
        ~String() { this->release(); };

        String(const String&) = delete;
        String& operator=(const String&) = delete;

        /// Move-construct, transferring ownership of the buffer.
        String(String&& o) noexcept { this->move_from(o); }

        /// Move-assign, releasing current storage and taking ownership from `o`.
        String& operator=(String&& o) noexcept {
            if(this != &o) {
                this->release();
                this->move_from(o);
            }
            return *this;
        }

        /// Get the allocator used by this string.
        Memory::Allocator* allocator() const { return this->m_alloc; }

        /// Get a null-terminated C string pointer.
        ///
        /// @return Pointer to internal buffer, or `""` if empty and unallocated.
        /// @note The returned pointer remains valid until the string is modified or reset.
        const char* c_str() const { return this->m_data ? this->m_data : ""; }

        /// Get writable pointer to the internal buffer.
        ///
        /// @warning Modifying the buffer directly can break invariants (e.g. missing null terminator).
        /// Prefer @ref assign, @ref append, or @ref push_back unless you know what you're doing.
        char* data() { return this->m_data; }

        /// Get read-only pointer to the internal buffer (may be null if unallocated).
        const char* data() const { return this->m_data; }

        /// Number of characters in the string (excluding null terminator).
        u64 size() const { return this->m_size; }

        /// Usable character capacity excluding the null terminator space.
        ///
        /// The allocated buffer typically has room for `capacity() + 1` characters.
        u64 capacity() const { return this->m_capacity; }

        /// True if the string has zero length.
        bool empty() const { return this->m_size == 0; }

        /// Get a non-owning view of the string contents.
        ///
        /// @return StringView spanning `[c_str(), c_str()+size())`.
        ///
        /// @warning The returned view is invalidated by any operation that may reallocate or modify the string.
        StringView view() const { return StringView{ c_str(), this->m_size }; }

        /// Clear the string to empty but keep capacity/buffer allocated.
        ///
        /// **Postcondition:** `size() == 0` and `c_str()[0] == '\0'`.
        void clear() {
            this->m_size = 0;
            if(this->m_data) this->m_data[0] = '\0';
        }

        /// Ensure capacity is at least `newCap` characters (excluding null terminator).
        ///
        /// @param newCap Desired capacity in characters (excluding the null terminator).
        ///
        /// **Growth policy:** Capacity grows exponentially (doubling), with a minimum initial capacity of 32.
        /// @note May reallocate; pointers/views into the string may be invalidated.
        /// **Errors:** On allocation/reallocation failure, asserts in Debug builds.
        void reserve(u64 newCap);

        /// Replace the contents of the string with `sv`.
        ///
        /// @param sv Source view (not required to be null-terminated).
        ///
        /// If `sv.data == nullptr` or `sv.size == 0`, the string is cleared.
        ///
        /// @note May reallocate; pointers/views into the string are invalidated.
        /// **Postcondition:** `c_str()` is null-terminated.
        /// **Errors:** On allocation/reallocation failure, asserts in Debug builds.
        void assign(StringView sv);

        /// Append `sv` to the end of the string.
        ///
        /// @param sv Source view to append.
        ///
        /// If `sv.data == nullptr` or `sv.size == 0`, this is a no-op.
        ///
        /// @note May reallocate; pointers/views into the string are invalidated.
        /// **Postcondition:** `c_str()` is null-terminated.
        /// **Errors:** On allocation/reallocation failure, asserts in Debug builds.
        void append(StringView sv);

        /// Append a single character to the end of the string.
        ///
        /// @param c Character to append.
        ///
        /// @note May reallocate; pointers/views into the string are invalidated.
        /// **Postcondition:** `c_str()` is null-terminated.
        /// **Errors:** On allocation/reallocation failure, asserts in Debug builds.
        void push_back(char c);

        /// Release the buffer and reset the string to empty/unallocated.
        ///
        /// **Behavior:**
        /// - If a buffer exists, frees `(capacity() + 1)` bytes (including null terminator storage).
        /// - Resets `data()` to null, `size()` and `capacity()` to 0.
        ///
        /// **Postcondition:** `data() == nullptr`, `size() == 0`, `capacity() == 0`.
        void release();

    private:
        Memory::Allocator* m_alloc = nullptr;
        char* m_data = nullptr;
        u64 m_size = 0;

        /// Usable character capacity excluding the null terminator.
        u64 m_capacity = 0;

        void ensure_alloc();
        void ensure_capacity(u64 needSize);
        void move_from(String& o);
    };
}

#endif