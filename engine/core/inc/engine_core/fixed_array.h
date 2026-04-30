#ifndef ENGINE_FIXED_ARRAY_H_
#define ENGINE_FIXED_ARRAY_H_

#include <engine_core/types.h>
#include <engine_core/memory.h>
#include <engine_core/assert.h>

#include <new>
#include <type_traits>
#include <utility>

/// @file fixed_array.h
/// @ingroup module_engine_core
/// Fixed-size owning array allocated from an engine allocator.
///
/// @ref ENGINE::FixedArray is a simple owning container:
/// - allocates storage for exactly `count` elements
/// - does not grow or shrink (no reallocation)
/// - move-only (copy disabled)
///
/// **Ownership:** Owns its element storage.
/// **Thread-safety:** Not thread-safe.
///
/// **Construction behavior:**
/// - For trivially default-constructible types, elements are *not* value-initialized (contents are indeterminate).
/// - For non-trivially default-constructible types, elements are default-constructed with placement-new.
///
/// **Failure model:** Allocation failures trigger assertions in Debug builds.
namespace ENGINE {

    /// Fixed-size owning array of `T`.
    ///
    /// @tparam T Element type.
    ///
    /// **Type requirements:**
    /// - If `T` is not trivially default constructible, it must be default-constructible.
    /// - If `T` is not trivially destructible, it must be destructible.
    template<typename T>
    class FixedArray {
    public:
        /// Construct an empty FixedArray (no allocation).
        FixedArray() = default;

        /// Allocate storage for exactly `count` elements.
        ///
        /// @param alloc Allocator used for backing storage. If null, defaults to the engine default allocator.
        /// @param count Number of elements to allocate.
        ///
        /// **Construction behavior:**
        /// - If `count == 0`, no allocation occurs.
        /// - If `T` is trivially default-constructible, elements are not initialized.
        /// - Otherwise, elements are default-constructed.
        ///
        /// **Errors:** On allocation failure, asserts in Debug builds.
        FixedArray(Allocator* alloc, u64 count)
            : m_alloc(alloc ? alloc : GetDefaultAllocator()), m_count(count) {

            if(this->m_count == 0) return;

            this->m_data = static_cast<T*>(Alloc(this->m_alloc, sizeof(T) * this->m_count, alignof(T)));
            ENGINE_ASSERT(this->m_data && "FixedArray allocation failed");

            if constexpr(std::is_trivially_default_constructible_v<T>) {
                // OK to do nothing; memory contains indeterminate values for POD.
                // If you want zero-init behavior, we can add an explicit ctor for that.
            }
            else {
                for(u64 i = 0; i < this->m_count; ++i)
                    new (this->m_data + i) T();
            }
        }

        /// Destroy the array and free its storage.
        ~FixedArray() { this->reset(); }

        FixedArray(const FixedArray&) = delete;
        FixedArray& operator=(const FixedArray&) = delete;

        /// Move-construct, transferring ownership of the backing storage.
        FixedArray(FixedArray&& o) noexcept { move_from(o); }

        /// Move-assign, releasing current storage and taking ownership from `o`.
        FixedArray& operator=(FixedArray&& o) noexcept {
            if(this != &o) { this->reset(); this->move_from(o); }
            return *this;
        }

        /// Number of elements in the array.
        u64 size() const { return this->m_count; }

        /// True if the array contains zero elements.
        bool empty() const { return this->m_count == 0; }

        /// Pointer to the backing storage (may be null if empty).
        T* data() { return this->m_data; }

        /// Pointer to the backing storage (const).
        const T* data() const { return this->m_data; }

        /// Element access with bounds check in Debug builds.
        ///
        /// **Debug:** Asserts `i < size()`.
        T& operator[](u64 i) {
            ENGINE_ASSERT(i < this->m_count);
            return this->m_data[i];
        }

        /// Element access with bounds check in Debug builds (const).
        const T& operator[](u64 i) const {
            ENGINE_ASSERT(i < this->m_count);
            return this->m_data[i];
        }

        /// Begin pointer for range-for iteration.
        T* begin() { return this->m_data; }

        /// End pointer for range-for iteration.
        T* end() { return this->m_data + this->m_count; }

        /// Begin pointer for range-for iteration (const).
        const T* begin() const { return this->m_data; }

        /// End pointer for range-for iteration (const).
        const T* end() const { return this->m_data + this->m_count; }

        /// Free storage and reset to empty.
        ///
        /// **Behavior:**
        /// - If no storage exists, sets size to 0 and returns.
        /// - If `T` is non-trivially destructible, calls destructors for all elements.
        /// - Frees backing storage via the allocator.
        ///
        /// **Postcondition:** `data() == nullptr`, `size() == 0`.
        void reset() {
            if(!this->m_data) {
                this->m_count = 0;
                return;
            }

            if constexpr(!std::is_trivially_destructible_v<T>) {
                for(u64 i = 0; i < this->m_count; ++i)
                    this->m_data[i].~T();
            }

            Free(this->m_alloc, this->m_data, sizeof(T) * this->m_count, alignof(T));
            this->m_data = nullptr;
            this->m_count = 0;
        }

    private:
        Allocator* m_alloc = nullptr;
        T* m_data = nullptr;
        u64 m_count = 0;

        /// Transfer ownership from another FixedArray.
        void move_from(FixedArray& o) {
            m_alloc = o.m_alloc;
            m_data = o.m_data;
            m_count = o.m_count;
            o.m_data = nullptr;
            o.m_count = 0;
        }
    };

} // namespace ENGINE

#endif