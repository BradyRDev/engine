#ifndef CORE_ARRAY_H_
#define CORE_ARRAY_H_

#include <core/types.h>
#include <core/memory.h>
#include <core/assert.h>
#include <core/log.h>

#include <utility>
#include <cstring>
#include <type_traits>

/// @file array.h
/// @ingroup module_engine_core
/// Dynamic array (vector-like) backed by an engine allocator.
///
/// @ref ENGINE::Array is an owning, resizable contiguous container similar to `std::vector`,
/// designed for engine usage:
/// - allocator-aware (uses engine @ref ENGINE::Allocator)
/// - move-only (copy disabled)
/// - growth by doubling
/// - optimized growth path for trivially-copyable element types
///
/// **Ownership:** Owns its element storage.
/// **Thread-safety:** Not thread-safe.
///
/// **Invalidation:**
/// - Any operation that grows capacity (reserve/resize/push_back/emplace_back/shrink_to_fit) invalidates
///   all pointers/references/iterators to elements.
/// - Operations that do not reallocate preserve pointers/references/iterators.
///
/// **Failure model:** Allocation failures trigger assertions in Debug builds.
namespace Container {

    /// Dynamic contiguous array of elements of type `T`.
    ///
    /// @tparam T Element type.
    ///
    /// **Type requirements:**
    /// - `T` must be move-constructible if `T` is not trivially copyable (for reallocation growth path).
    /// - `T` must be default-constructible for `resize(newSize)` when growing.
    ///
    /// @note For non-trivially-destructible `T`, elements are destroyed explicitly on clear/shrink/destruction.
    template<typename T>
    class Array {
    public:
        /// Construct an empty array with no allocator selected yet.
        ///
        /// The allocator will be lazily set to the default allocator on first growth if none is provided.
        Array() = default;

        /// Construct an empty array using a specific allocator.
        /// @param alloc Allocator to use for storage. May be null (lazy default on first growth).
        explicit Array(Memory::Allocator* alloc) : m_alloc(alloc) {}

        /// Construct an array and reserve capacity.
        /// @param alloc Allocator to use for storage. May be null (lazy default on first growth).
        /// @param reserveCnt Initial capacity to reserve.
        Array(Memory::Allocator* alloc, u64 reserveCnt) : m_alloc(alloc) {
            this->reserve(reserveCnt);
        }

        /// Destroy the array and free its storage.
        ~Array() {
            this->destroy_and_free();
        }

        // Non-copyable by default (engine-friendly).
        Array(const Array&) = delete;
        Array& operator=(const Array&) = delete;

        /// Move-construct, transferring ownership of the buffer.
        Array(Array&& other) noexcept {
            this->move_from(other);
        }

        /// Move-assign, releasing current storage and taking ownership from `other`.
        Array& operator=(Array&& other) noexcept {
            if(this != &other) {
                this->destroy_and_free();
                this->move_from(other);
            }
            return *this;
        }

        /// Set the allocator used by this array.
        ///
        /// @param alloc Allocator to use going forward.
        ///
        /// **Precondition:** Array must be empty (`size() == 0`).
        /// @warning Changing allocators for a non-empty array would require re-homing storage.
        void setAllocator(Memory::Allocator* alloc) {
            // Only safe to change allocator when empty (or you implement re-home).
            CORE_ASSERT(m_size == 0 && "setAllocator only allowed when Array is empty");
            this->m_alloc = alloc;
        }

        /// Get the allocator used by this array (may be null until first growth).
        Memory::Allocator* allocator() const { return this->m_alloc; }

        /// Number of elements currently stored.
        u64 size() const { return this->m_size; }

        /// Current element capacity.
        u64 capacity() const { return this->m_capacity; }

        /// True if the array has no elements.
        bool empty() const { return this->m_size == 0; }

        /// Pointer to the element storage (may be null if empty and unallocated).
        T* data() { return this->m_data; }

        /// Pointer to the element storage (const).
        const T* data() const { return this->m_data; }

        /// Element access with bounds check in Debug builds.
        ///
        /// **Debug:** Asserts `i < size()`.
        T& operator[](u64 i) {
            CORE_ASSERT(i < this->m_size);
            return this->m_data[i];
        }

        /// Element access with bounds check in Debug builds (const).
        const T& operator[](u64 i) const {
            CORE_ASSERT(i < this->m_size);
            return this->m_data[i];
        }

        /// Begin pointer for range-for iteration.
        T* begin() { return this->m_data; }

        /// End pointer for range-for iteration.
        T* end() { return this->m_data + this->m_size; }

        /// Begin pointer for range-for iteration (const).
        const T* begin() const { return this->m_data; }

        /// End pointer for range-for iteration (const).
        const T* end() const { return this->m_data + this->m_size; }

        /// Destroy all elements but keep capacity/buffer allocated.
        void clear() {
            destroy_range(0, this->m_size);
            this->m_size = 0;
        }

        /// Ensure capacity is at least `newCap` elements.
        ///
        /// @param newCap Desired capacity.
        ///
        /// @note May reallocate; pointers/references/iterators may be invalidated.
        /// **Errors:** Allocation failures assert in Debug builds.
        void reserve(u64 newCap) {
            if(newCap <= this->m_capacity) return;
            this->grow_to(newCap);
        }

        /// Reallocate storage to exactly newCap elements.
        ///
        /// Supports both growing and shrinking capacity.
        ///
        /// Preconditions:
        /// - newCap >= m_size
        /// - newCap > 0
        ///
        /// For trivially copyable types, attempts allocator realloc
        /// before falling back to alloc + memcpy + free.
        ///
        /// For non-trivial types, move-constructs elements into
        /// new storage and destroys the originals.
        void reallocate_to(u64 newCap) {
            CORE_ASSERT(newCap >= this->m_size);
            CORE_ASSERT(newCap > 0);

            if(newCap == this->m_capacity)
                return;

            if(!this->m_alloc)
                this->m_alloc = Memory::GetDefaultAllocator();

            CORE_ASSERT(this->m_alloc != nullptr);

            // Guard against allocation size overflow.
            if(newCap > static_cast<u64>(SIZE_MAX) / sizeof(T)) {
                CORE_LOG_ERROR("Array::reallocate_to capacity overflow");
                CORE_ASSERT(false && "Array capacity overflow");
                return;
            }

            const u64 newBytes = sizeof(T) * newCap;
            const u64 oldBytes = sizeof(T) * this->m_capacity;

            if constexpr(std::is_trivially_copyable_v<T>) {
                void* newMem = nullptr;

                if(this->m_alloc->realloc) {
                    newMem = Memory::Realloc(this->m_alloc, this->m_data, oldBytes, newBytes, alignof(T));
                }

                if(!newMem) {
                    newMem = Memory::Alloc(this->m_alloc, newBytes, alignof(T));

                    if(!newMem) {
                        CORE_LOG_ERROR("Array::reallocate_to FAILED: newCap=%llu oldCap=%llu", (unsigned long long)newCap, (unsigned long long)this->m_capacity);
                        CORE_ASSERT(false && "Array allocation failed");
                        return;
                    }

                    if(this->m_data && this->m_size > 0) {
                        std::memcpy(newMem, this->m_data, sizeof(T) * this->m_size);
                    }

                    if(this->m_data) {
                        Memory::Free(this->m_alloc, this->m_data, oldBytes, alignof(T));
                    }
                }

                this->m_data = static_cast<T*>(newMem);
            }
            else {
                T* newData = static_cast<T*>(Memory::Alloc(this->m_alloc, newBytes, alignof(T)));

                if(!newData) {
                    CORE_LOG_ERROR("Array::reallocate_to FAILED: newCap=%llu oldCap=%llu", (unsigned long long)newCap, (unsigned long long)this->m_capacity);
                    CORE_ASSERT(false && "Array allocation failed");
                    return;
                }

                for(u64 i = 0; i < this->m_size; ++i) {
                    new (newData + i) T(std::move(this->m_data[i]));
                }

                this->destroy_range(0, this->m_size);

                if(this->m_data) {
                    Memory::Free(this->m_alloc, this->m_data, oldBytes, alignof(T));
                }

                this->m_data = newData;
            }

            this->m_capacity = newCap;
        }

        /// Resize the array to contain `newSize` elements.
        ///
        /// - If shrinking, destroys elements in `[newSize, oldSize)`.
        /// - If growing, default-constructs new elements.
        ///
        /// @param newSize New element count.
        ///
        /// @note Growing may reallocate; pointers/references/iterators may be invalidated.
        /// **Type requirements:** `T` must be default-constructible when growing.
        void resize(u64 newSize) {
            if(newSize < this->m_size) {
                this->destroy_range(newSize, this->m_size);
                this->m_size = newSize;
                return;
            }

            if(newSize > this->m_capacity)
                this->grow_to(this->growth_capacity(newSize));

            // default-construct new elements
            for(u64 i = this->m_size; i < newSize; ++i) {
                new (this->m_data + i) T();
            }
            this->m_size = newSize;
        }

        /// Append a copy of `v` to the end of the array.
        ///
        /// @note May grow and reallocate; pointers/references/iterators may be invalidated.
        void push_back(const T& v) {
            if(this->m_size == this->m_capacity)
                this->grow_to(this->growth_capacity(this->m_size + 1));

            new (this->m_data + this->m_size) T(v);
            ++this->m_size;
        }

        /// Append `v` (moved) to the end of the array.
        ///
        /// @note May grow and reallocate; pointers/references/iterators may be invalidated.
        void push_back(T&& v) {
            if(this->m_size == this->m_capacity)
                this->grow_to(this->growth_capacity(this->m_size + 1));

            new (this->m_data + this->m_size) T(std::move(v));
            ++this->m_size;
        }

        /// Construct an element in-place at the end of the array.
        ///
        /// @tparam Args Constructor argument types.
        /// @param args Arguments forwarded to `T` constructor.
        /// @return Reference to the newly constructed element.
        ///
        /// @note May grow and reallocate; pointers/references/iterators may be invalidated.
        template<typename... Args>
        T& emplace_back(Args&&... args) {
            if(this->m_size == this->m_capacity)
                this->grow_to(this->growth_capacity(m_size + 1));

            T* p = new (this->m_data + this->m_size) T(std::forward<Args>(args)...);
            ++this->m_size;
            return *p;
        }

        /// Remove the last element.
        ///
        /// **Debug:** Asserts `size() > 0`.
        void pop_back() {
            CORE_ASSERT(this->m_size > 0);
            this->m_data[this->m_size - 1].~T();
            --this->m_size;
        }

        /// Reduce capacity to match size (or free all storage if size == 0).
        ///
        /// @note May reallocate; pointers/references/iterators may be invalidated.
        void shrink_to_fit() {
            if(this->m_size == this->m_capacity)
                return;

            if(this->m_size == 0) {
                this->destroy_and_free();
                return;
            }

            this->reallocate_to(this->m_size);
        }

        void reset() { this->destroy_and_free(); }

    private:
        Memory::Allocator* m_alloc = nullptr;
        T* m_data = nullptr;
        u64 m_size = 0;
        u64 m_capacity = 0;

        /// Compute growth capacity for a required size.
        ///
        /// Growth policy:
        /// - minimum capacity is 8
        /// - doubles until it satisfies `need`
        u64 growth_capacity(u64 need) const {
            u64 cap = (this->m_capacity == 0) ? 8 : this->m_capacity;
            while(cap < need) {
                if(cap > UINT64_MAX / 2)
                    return need;
                cap *= 2;
            }
            return cap;
        }

        /// Destroy elements in the range `[from, to)`.
        ///
        /// No-op for trivially destructible types.
        void destroy_range(u64 from, u64 to) {
            if constexpr(!std::is_trivially_destructible_v<T>) {
                for(u64 i = from; i < to; ++i)
                    this->m_data[i].~T();
            }
        }

        /// Destroy all elements and free the backing buffer.
        void destroy_and_free() {
            if(!m_data)
                return;

            this->destroy_range(0, m_size);

            // Free the whole buffer
            CORE_ASSERT(m_alloc && "Array has data but no allocator");
            Memory::Free(m_alloc, m_data, sizeof(T) * m_capacity, alignof(T));

            this->m_data = nullptr;
            this->m_size = 0;
            this->m_capacity = 0;
        }

        /// Move internal state from another array.
        void move_from(Array& other) {
            this->m_alloc = other.m_alloc;
            this->m_data = other.m_data;
            this->m_size = other.m_size;
            this->m_capacity = other.m_capacity;

            other.m_data = nullptr;
            other.m_size = 0;
            other.m_capacity = 0;
        }

        /// Grow capacity to exactly `newCap` (must be > current capacity).
        ///
        /// For trivially copyable `T`, uses realloc when available, otherwise alloc+memcpy+free.
        /// For non-trivial `T`, allocates new storage and move-constructs elements.
        ///
        /// **Errors:** Allocation failures assert in Debug builds.
        void grow_to(u64 newCap) {
            CORE_ASSERT(newCap > this->m_capacity);
            this->reallocate_to(newCap);
        }
    };

} // namespace ENGINE

#endif