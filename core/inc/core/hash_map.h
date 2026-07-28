#ifndef CORE_HASH_MAP_H_
#define CORE_HASH_MAP_H_

#include <core/types.h>
#include <core/memory.h>
#include <core/assert.h>
#include <core/string.h>
#include <core/string_view.h>

#include <new>
#include <utility>
#include <type_traits>

/// @file hash_map.h
/// @ingroup module_engine_core
/// Hash map with open addressing and Robin Hood hashing.
///
/// **Algorithm:**
/// - Open addressing with linear probing
/// - Robin Hood insertion (steal slots when incoming DIB is larger)
/// - Backshift deletion to preserve probe clusters
///
/// **Complexity (average):**
/// - find/insert/erase: O(1)
/// - rehash: O(n)
///
/// **Invalidation:**
/// - Any operation that triggers rehash invalidates pointers/references to values and iterators.
/// - `erase()` invalidates pointers/references/iterators to the erased element; other pointers may remain valid
///   unless rehash occurs (this implementation does not shrink automatically).
///
/// **Thread-safety:** Not thread-safe.
namespace Container {

    // --- Hash / Eq traits ---

    /// Compute a 64-bit FNV-1a hash over a byte sequence.
    ///
    /// @param data Pointer to bytes.
    /// @param size Number of bytes.
    /// @return 64-bit hash.
    ///
    /// @note This is a simple, fast non-cryptographic hash suitable for hash tables.
    inline u64 HashBytes_FNV1a(const void* data, u64 size) {
        const u8* p = static_cast<const u8*>(data);
        u64 h = 14695981039346656037ull;
        for(u64 i = 0; i < size; ++i) {
            h ^= (u64)p[i];
            h *= 1099511628211ull;
        }
        return h;
    }

    /// Hash functor trait for keys.
    ///
    /// Specialize this for custom key types.
    /// The primary template intentionally fails to compile if used.
    template<typename K>
    struct Hash {
        u64 operator()(const K& k) const {
            // If you hit this assert, add a specialization for your key type.
            static_assert(sizeof(K) == 0, "ENGINE::Hash<K> not specialized for this key type.");
            return 0;
        }
    };

    template<>
    struct Hash<void*> {
        u64 operator()(void* p) const {
            u64 v = (u64)(uintptr_t)p;
            return v * 11400714819323198485ull;
        }
    };

    template<>
    struct Hash<const void*> {
        u64 operator()(const void* p) const {
            u64 v = (u64)(uintptr_t)p;
            return v * 11400714819323198485ull;
        }
    };

    /// Hash specialization for @ref StringView.
    template<>
    struct Hash<StringView> {
        u64 operator()(StringView sv) const {
            return HashBytes_FNV1a(sv.data, sv.size);
        }
    };

    /// Hash specialization for @ref String.
    template<>
    struct Hash<String> {
        u64 operator()(const String& s) const {
            return HashBytes_FNV1a(s.data(), s.size()); // bytes
        }
    };

    /// Equality functor trait for keys.
    ///
    /// The default implementation uses `operator==`.
    /// Specialize for types requiring custom equality (e.g. StringView).
    template<typename K>
    struct Eq {
        bool operator()(const K& a, const K& b) const {
            return a == b;
        }
    };

    /// Equality specialization for @ref StringView.
    template<>
    struct Eq<StringView> {
        bool operator()(StringView a, StringView b) const {
            return SV_Equals(a, b);
        }
    };

    /// Equality specialization for @ref String.
    template<>
    struct Eq<String> {
        bool operator()(const String& a, const String& b) const {
            return SV_Equals(a.view(), b.view());
        }
    };

    /// Integer hash specializations.
    ///
    /// Good enough for IDs/handles; can be improved later if needed.
    template<> struct Hash<u32> { u64 operator()(u32 v) const { return (u64)v * 11400714819323198485ull; } };
    template<> struct Hash<u64> { u64 operator()(u64 v) const { return v * 11400714819323198485ull; } };
    template<> struct Hash<i32> { u64 operator()(i32 v) const { return Hash<u32>{}((u32)v); } };
    template<> struct Hash<i64> { u64 operator()(i64 v) const { return Hash<u64>{}((u64)v); } };

    // --- HashMap ---

    /// Hash map from key `K` to value `V`.
    ///
    /// Uses open addressing + Robin Hood hashing for good performance with high cache locality.
    /// Empty slots are identified by `hash == 0`, so stored hashes are forced non-zero.
    ///
    /// @tparam K Key type.
    /// @tparam V Value type.
    /// @tparam Hasher Hash functor type (defaults to @ref ENGINE::Hash<K>).
    /// @tparam KeyEq Equality functor type (defaults to @ref ENGINE::Eq<K>).
    ///
    /// **Requirements:**
    /// - `K` and `V` must be move-constructible.
    /// - For `insert(const K&, const V&)`, `K` and `V` must be copy-constructible.
    ///
    /// **Load factor:**
    /// - Max load factor is `0.70` (see `kMaxLoad`).
    /// 
    /// @note Keys/values are constructed only for occupied slots; empty slots contain uninitialized storage.
    ///
    /// **Thread-safety:** Not thread-safe.
    template<typename K, typename V, typename Hasher = Hash<K>, typename KeyEq = Eq<K>>
    class HashMap {
    public:
        /// Construct an empty map using the engine default allocator.
        HashMap() = default;

        /// Construct an empty map using a specific allocator.
        /// @param alloc Allocator to use for table storage. If null, defaults to the engine default allocator.
        explicit HashMap(Memory::Allocator* alloc) : m_alloc(alloc ? alloc : Memory::GetDefaultAllocator()) {}

        /// Destroy the map and release its table storage.
        ~HashMap() { release(); }

        HashMap(const HashMap&) = delete;
        HashMap& operator=(const HashMap&) = delete;

        /// Move-construct a map.
        HashMap(HashMap&& o) noexcept { move_from(o); }

        /// Move-assign a map (releases current storage).
        HashMap& operator=(HashMap&& o) noexcept {
            if(this != &o) {
                release();
                move_from(o);
            }
            return *this;
        }

        /// Initialize the map with an allocator and an initial capacity.
        ///
        /// @param alloc Allocator to use for the table. If null, defaults to engine default allocator.
        /// @param initialCapacity Requested initial capacity (rounded up to a power of two; minimum 16).
        /// @return True on success; false if allocation fails.
        ///
        /// @note Calling init() discards current contents (same as reset()).
        bool init(Memory::Allocator* alloc, u64 initialCapacity = 16) {
            this->release();
            m_alloc = alloc ? alloc : Memory::GetDefaultAllocator();
            return this->rehash(next_pow2(initialCapacity < 16 ? 16 : initialCapacity));
        }

        /// Remove all elements but keep the table allocated.
        ///
        /// @note Does not shrink capacity.
        void clear() {
            destroy_all();
            // keep table allocated
            for(u64 i = 0; i < m_cap; ++i)
                m_slots[i].hash = 0;
            m_size = 0;
        }

        /// Destroy all elements and free the table storage.
        void release() {
            if(!m_slots) return;
            destroy_all();
            const u64 bytes = m_cap * sizeof(Slot);
            Memory::Allocator* a = alloc_or_default();
            Memory::Free(a, m_slots, bytes, alignof(Slot));
            m_slots = nullptr;
            m_cap = 0;
            m_size = 0;
        }

        /// Number of elements in the map.
        u64 size() const { return m_size; }

        /// Current slot capacity (power of two, minimum 16 when allocated).
        u64 capacity() const { return m_cap; }

        /// True if the map contains no elements.
        bool empty() const { return m_size == 0; }

        /// Reserve enough capacity for at least `n` elements at the configured max load factor.
        ///
        /// @param n Desired element count.
        /// @return True on success; false if reallocation fails.
        ///
        /// @note May rehash, which invalidates pointers/references/iterators.
        bool reserve(u64 n) {
            const u64 needCap = needed_capacity_for(n);
            if(needCap <= m_cap) return true;
            return rehash(needCap);
        }

        /// Find pointer to value or nullptr if not found.
        ///
        /// @param key Key to look up.
        /// @return Pointer to value, or nullptr.
        V* find(const K& key) { return find_impl(key); }

        /// Find pointer to value or nullptr if not found (const).
        const V* find(const K& key) const { return const_cast<HashMap*>(this)->find_impl(key); }

        /// Return true if `key` exists.
        bool contains(const K& key) const { return find(key) != nullptr; }

        /// Insert or overwrite. Returns true if inserted new, false if overwritten.
        ///
        /// @param key Key to insert.
        /// @param value Value to insert.
        /// @return True if inserted a new key; false if an existing key was overwritten.
        ///
        /// @note May rehash, which invalidates pointers/references/iterators.
        template<typename KK, typename VV>
        bool insert_or_assign(KK&& key, VV&& value) {
            ensure_table();

            if(would_grow(m_size + 1)) {
                if(!rehash(m_cap ? m_cap * 2 : 16))
                    return false;
            }

            const u64 h = normalize_hash(m_hasher((const K&)key));
            u64 idx = h & (m_cap - 1);
            u64 dib = 0;

            // We'll carry the incoming (hash,key,value) and swap as needed (Robin Hood).
            u64 curHash = h;
            K curKey(std::forward<KK>(key));
            V curVal(std::forward<VV>(value));

            while(true) {
                Slot& s = m_slots[idx];

                if(s.hash == 0) {
                    // Empty slot: place.
                    s.hash = curHash;
                    new (&s.key) K((K&&)curKey);
                    new (&s.val) V((V&&)curVal);
                    ++m_size;
                    return true;
                }

                if(s.hash == curHash && m_eq(s.key, (const K&)curKey)) {
                    // Overwrite existing value.
                    s.val = (V&&)curVal;
                    return false;
                }

                const u64 sDib = slot_dib(s.hash, idx);
                if(sDib < dib) {
                    // Robin Hood swap: incoming has suffered more -> steal this slot.
                    // Swap payloads (hash+key+val), then continue with displaced entry.
                    std::swap(s.hash, curHash);
                    std::swap(s.key, curKey);
                    std::swap(s.val, curVal);
                    dib = sDib;
                }

                idx = (idx + 1) & (m_cap - 1);
                ++dib;
            }
        }

        /// Insert only if absent (copying). Returns true if inserted, false if already existed.
        ///
        /// Requires `K` and `V` to be copy-constructible.
        bool insert(const K& key, const V& value) {
            // Use a copy insert path (requires copyable K/V)
            return insert_or_assign(K(key), V(value));
        }

        /// Insert only if absent (does NOT overwrite).
        ///
        /// @param key Key to insert.
        /// @param value Value to insert.
        /// @return True if inserted; false if already present or on allocation failure.
        ///
        /// @note May rehash, which invalidates pointers/references/iterators.
        template<typename KK, typename VV>
        bool try_insert(KK&& key, VV&& value) {
            ensure_table();

            if(would_grow(m_size + 1)) {
                if(!rehash(m_cap ? m_cap * 2 : 16))
                    return false;
            }

            const u64 h = normalize_hash(m_hasher((const K&)key));
            u64 idx = h & (m_cap - 1);
            u64 dib = 0;

            u64 curHash = h;
            K   curKey(std::forward<KK>(key));
            V   curVal(std::forward<VV>(value));

            while(true) {
                Slot& s = m_slots[idx];

                if(s.hash == 0) {
                    s.hash = curHash;
                    new (&s.key) K(std::move(curKey));
                    new (&s.val) V(std::move(curVal));
                    ++m_size;
                    return true;
                }

                if(s.hash == curHash && m_eq(s.key, (const K&)curKey)) {
                    return false; // already exists, do not overwrite
                }

                const u64 sDib = slot_dib(s.hash, idx);
                if(sDib < dib) {
                    std::swap(s.hash, curHash);
                    std::swap(s.key, curKey);
                    std::swap(s.val, curVal);
                    dib = sDib;
                }

                idx = (idx + 1) & (m_cap - 1);
                ++dib;
            }
        }

        /// Erase an element by key.
        ///
        /// @param key Key to erase.
        /// @return True if found and erased; false if not found.
        ///
        /// @note Uses backshift deletion to maintain probe clusters.
        bool erase(const K& key) {
            if(!m_slots || m_cap == 0) return false;

            const u64 h = normalize_hash(m_hasher(key));
            u64 idx = h & (m_cap - 1);

            while(true) {
                Slot& s = m_slots[idx];

                if(s.hash == 0)
                    return false; // hit empty -> not found

                const u64 dib = slot_dib(s.hash, idx);
                const u64 probeDib = slot_dib(h, idx);

                // If we've probed further than any possible matching entry, stop early.
                if(dib < probeDib)
                    return false;

                if(s.hash == h && m_eq(s.key, key)) {
                    // Destroy this slot and backshift.
                    destroy_slot(idx);
                    backshift_delete(idx);
                    --m_size;
                    return true;
                }

                idx = (idx + 1) & (m_cap - 1);
            }
        }

        /// Iterate over entries (skips empty slots).
        ///
        /// @tparam Fn Callable type.
        /// @param fn Called as `fn(key, value)` for each element.
        ///
        /// @note Iteration order is unspecified and depends on the table layout.
        /// @warning Modifying the map inside the callback may invalidate iteration.
        template<typename Fn>
        void for_each(Fn&& fn) {
            if(!m_slots) return;
            for(u64 i = 0; i < m_cap; ++i) {
                if(m_slots[i].hash != 0)
                    fn(m_slots[i].key, m_slots[i].val);
            }
        }

        template<typename Fn>
        void for_each(Fn&& fn) const {
            if(!m_slots) return;
            for(u64 i = 0; i < m_cap; ++i) {
                if(m_slots[i].hash != 0)
                    fn(m_slots[i].key, m_slots[i].val);
            }
        }

        /// Heterogeneous lookup for `HashMap<String, V>` using `StringView` without allocating.
        ///
        /// Only enabled when `K == String`.
        template<typename KK = K>
        std::enable_if_t<std::is_same_v<KK, String>, V*> find(StringView key) {
            return find_stringview_impl(key);
        }

        /// Heterogeneous lookup for `HashMap<String, V>` using `StringView` without allocating (const).
        template<typename KK = K>
        std::enable_if_t<std::is_same_v<KK, String>, const V*> find(StringView key) const {
            return const_cast<HashMap*>(this)->find_stringview_impl(key);
        }

        /// Heterogeneous erase for `HashMap<String, V>` using `StringView` without allocating.
        template<typename KK = K>
        std::enable_if_t<std::is_same_v<KK, String>, bool> erase(StringView key) {
            return erase_stringview_impl(key);
        }

        /// Forward iterator over occupied slots.
        ///
        /// @note Iteration order is unspecified.
        /// @warning Any operation that rehashes invalidates all iterators.
        class Iterator {
        public:
            Iterator(HashMap::Slot* slots, u64 cap, u64 i) : m_slots(slots), m_cap(cap), m_i(i) { skip(); }

            bool operator!=(const Iterator& o) const { return m_i != o.m_i; }

            void operator++() { ++m_i; skip(); }

            /// Current key (reference).
            K& key() const { return m_slots[m_i].key; }

            /// Current value (reference).
            V& value() const { return m_slots[m_i].val; }

        private:
            HashMap::Slot* m_slots = nullptr;
            u64 m_cap = 0;
            u64 m_i = 0;

            void skip() {
                while(m_i < m_cap && m_slots[m_i].hash == 0) ++m_i;
            }
        };

        /// Forward const-iterator over occupied slots.
        class ConstIterator {
        public:
            ConstIterator(const HashMap::Slot* slots, u64 cap, u64 i) : m_slots(slots), m_cap(cap), m_i(i) { skip(); }

            bool operator!=(const ConstIterator& o) const { return m_i != o.m_i; }

            void operator++() { ++m_i; skip(); }

            const K& key() const { return m_slots[m_i].key; }
            const V& value() const { return m_slots[m_i].val; }

        private:
            const HashMap::Slot* m_slots = nullptr;
            u64 m_cap = 0;
            u64 m_i = 0;

            void skip() {
                while(m_i < m_cap && m_slots[m_i].hash == 0) ++m_i;
            }
        };

        /// Begin iterator.
        Iterator begin() { return Iterator(m_slots, m_cap, 0); }

        /// End iterator.
        Iterator end() { return Iterator(m_slots, m_cap, m_cap); }

        /// Begin const iterator.
        ConstIterator begin() const { return ConstIterator(m_slots, m_cap, 0); }

        /// End const iterator.
        ConstIterator end()   const { return ConstIterator(m_slots, m_cap, m_cap); }

    private:
        /// Table slot. `hash == 0` means empty.
        ///
        /// @note Keys/values are constructed only for occupied slots (via placement-new).
        struct Slot {
            u64 hash = 0; // 0 empty, non-zero occupied
            K   key;
            V   val;
        };

        Memory::Allocator* m_alloc = nullptr;
        Slot* m_slots = nullptr;
        u64 m_cap = 0;
        u64 m_size = 0;

        Hasher m_hasher{};
        KeyEq  m_eq{};

        static constexpr f64 kMaxLoad = 0.70;

        Memory::Allocator* alloc_or_default() {
            if(!m_alloc) m_alloc = Memory::GetDefaultAllocator();
            return m_alloc;
        }

        Memory::Allocator* alloc_or_default() const {
            return m_alloc ? m_alloc : Memory::GetDefaultAllocator(); // const: don't mutate
        }

        void ensure_table() {
            if(!m_slots) {
                alloc_or_default();    // lock allocator choice
                (void)rehash(16);
            }
        }

        bool would_grow(u64 nextSize) const {
            if(m_cap == 0) return true;
            return (f64)nextSize > (f64)m_cap * kMaxLoad;
        }

        u64 needed_capacity_for(u64 n) const {
            u64 cap = 16;
            const f64 need = (f64)n / kMaxLoad;
            while((f64)cap < need) cap *= 2;
            return cap;
        }

        static u64 normalize_hash(u64 h) {
            // Reserve 0 for empty. Force non-zero.
            h |= 1ull;
            return h;
        }

        u64 slot_dib(u64 hash, u64 idx) const {
            const u64 home = hash & (m_cap - 1);
            return (idx + m_cap - home) & (m_cap - 1);
        }

        void destroy_slot(u64 idx) {
            Slot& s = m_slots[idx];
            CORE_ASSERT(s.hash != 0);
            s.key.~K();
            s.val.~V();
            s.hash = 0;
        }

        void backshift_delete(u64 hole) {
            // Shift subsequent entries backward until we reach one in its home bucket (DIB == 0) or an empty slot.
            u64 idx = (hole + 1) & (m_cap - 1);

            while(true) {
                Slot& s = m_slots[idx];
                if(s.hash == 0) {
                    // End of cluster.
                    return;
                }

                const u64 dib = slot_dib(s.hash, idx);
                if(dib == 0) {
                    // This entry is in its home bucket; cannot move it back.
                    return;
                }

                // Move this entry back into the hole.
                Slot& h = m_slots[hole];
                h.hash = s.hash;

                new (&h.key) K(std::move(s.key));
                new (&h.val) V(std::move(s.val));

                s.key.~K();
                s.val.~V();
                s.hash = 0;

                hole = idx;
                idx = (idx + 1) & (m_cap - 1);
            }
        }

        void destroy_all() {
            if(!m_slots) return;
            for(u64 i = 0; i < m_cap; ++i) {
                if(m_slots[i].hash != 0) {
                    m_slots[i].key.~K();
                    m_slots[i].val.~V();
                    m_slots[i].hash = 0;
                }
            }
            m_size = 0;
        }

        bool rehash(u64 newCap) {
            newCap = next_pow2(newCap < 16 ? 16 : newCap);

            Slot* oldSlots = m_slots;
            const u64 oldCap = m_cap;

            // allocate new table
            const u64 bytes = newCap * sizeof(Slot);
            Memory::Allocator* a = alloc_or_default();
            Slot* newSlots = static_cast<Slot*>(Alloc(a, bytes, alignof(Slot)));
            if(!newSlots) {
                CORE_LOG_ERROR(
                    "HashMap::rehash alloc FAILED: newCap=%llu bytes=%llu align=%llu alloc=%s (%p) default=%s (%p)",
                    (unsigned long long)newCap,
                    (unsigned long long)bytes,
                    (unsigned long long)alignof(Slot),
                    a ? (a->name ? a->name : "Allocator") : "NULL_ALLOC",
                    (void*)a,
                    Memory::GetDefaultAllocator() ? (Memory::GetDefaultAllocator()->name ? Memory::GetDefaultAllocator()->name : "Default") : "NULL_DEFAULT",
                    (void*)Memory::GetDefaultAllocator()
                );
                return false;
            }

            // zero hashes to mark empty; we will placement-new keys/vals only for occupied slots
            for(u64 i = 0; i < newCap; ++i)
                newSlots[i].hash = 0;

            m_slots = newSlots;
            m_cap = newCap;
            m_size = 0;

            // reinsert old
            if(oldSlots) {
                for(u64 i = 0; i < oldCap; ++i) {
                    if(oldSlots[i].hash != 0) {
                        // move insert existing slot
                        insert_moved(oldSlots[i].hash, std::move(oldSlots[i].key), std::move(oldSlots[i].val));
                        oldSlots[i].key.~K();
                        oldSlots[i].val.~V();
                    }
                }

                const u64 oldBytes = oldCap * sizeof(Slot);
                Free(a, oldSlots, oldBytes, alignof(Slot));
            }

            return true;
        }

        void insert_moved(u64 hash, K&& key, V&& val) {
            const u64 h = hash; // already normalized and non-zero
            u64 idx = h & (m_cap - 1);
            u64 dib = 0;

            u64 curHash = h;
            K curKey = std::move(key);
            V curVal = std::move(val);

            while(true) {
                Slot& s = m_slots[idx];
                if(s.hash == 0) {
                    s.hash = curHash;
                    new (&s.key) K(std::move(curKey));
                    new (&s.val) V(std::move(curVal));
                    ++m_size;
                    return;
                }

                const u64 sDib = slot_dib(s.hash, idx);
                if(sDib < dib) {
                    std::swap(s.hash, curHash);
                    std::swap(s.key, curKey);
                    std::swap(s.val, curVal);
                    dib = sDib;
                }

                idx = (idx + 1) & (m_cap - 1);
                ++dib;
            }
        }

        V* find_impl(const K& key) {
            if(!m_slots || m_cap == 0) return nullptr;

            const u64 h = normalize_hash(m_hasher(key));
            u64 idx = h & (m_cap - 1);

            while(true) {
                Slot& s = m_slots[idx];

                if(s.hash == 0)
                    return nullptr;

                const u64 dib = slot_dib(s.hash, idx);
                const u64 probeDib = slot_dib(h, idx);

                if(dib < probeDib)
                    return nullptr;

                if(s.hash == h && m_eq(s.key, key))
                    return &s.val;

                idx = (idx + 1) & (m_cap - 1);
            }
        }

        static bool is_pow2(u64 v) { return v && ((v & (v - 1)) == 0); }

        static u64 next_pow2(u64 v) {
            if(v <= 1) return 1;
            --v;
            v |= v >> 1;
            v |= v >> 2;
            v |= v >> 4;
            v |= v >> 8;
            v |= v >> 16;
            v |= v >> 32;
            return v + 1;
        }

        void move_from(HashMap& o) {
            m_alloc = o.m_alloc;
            m_slots = o.m_slots;
            m_cap = o.m_cap;
            m_size = o.m_size;
            m_hasher = o.m_hasher;
            m_eq = o.m_eq;

            o.m_slots = nullptr;
            o.m_cap = 0;
            o.m_size = 0;
        }

        V* find_stringview_impl(StringView key) {
            if(!m_slots || m_cap == 0) return nullptr;

            const u64 h = normalize_hash(Hash<StringView>{}(key));
            u64 idx = h & (m_cap - 1);

            while(true) {
                Slot& s = m_slots[idx];

                if(s.hash == 0)
                    return nullptr;

                const u64 dib = slot_dib(s.hash, idx);
                const u64 probeDib = slot_dib(h, idx);

                if(dib < probeDib)
                    return nullptr;

                if(s.hash == h && SV_Equals(s.key.view(), key))
                    return &s.val;

                idx = (idx + 1) & (m_cap - 1);
            }
        }

        bool erase_stringview_impl(StringView key) {
            if(!m_slots || m_cap == 0) return false;

            const u64 h = normalize_hash(Hash<StringView>{}(key));
            u64 idx = h & (m_cap - 1);

            while(true) {
                Slot& s = m_slots[idx];

                if(s.hash == 0)
                    return false;

                const u64 dib = slot_dib(s.hash, idx);
                const u64 probeDib = slot_dib(h, idx);

                if(dib < probeDib)
                    return false;

                if(s.hash == h && SV_Equals(s.key.view(), key)) {
                    destroy_slot(idx);
                    backshift_delete(idx);
                    --m_size;
                    return true;
                }

                idx = (idx + 1) & (m_cap - 1);
            }
        }
    };

}

#endif