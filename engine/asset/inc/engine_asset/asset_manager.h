#ifndef ENGINE_ASSET_MANAGER_H_
#define ENGINE_ASSET_MANAGER_H_

#include <core/hash_map.h>
#include <core/array.h>
#include <core/string.h>
#include <core/memory.h>
#include <core/types.h>

#include <engine_asset/asset_handle.h>
#include <engine_asset/asset_type.h>

namespace ENGINE {

    enum class AssetState : u8 {
        Invalid = 0,
        Unloaded = 1,
        Loading = 2,
        Ready = 3,
        Failed = 4,
        Unloading = 5
    };

    class AssetManager {
    public:
        bool init(Memory::Allocator* alloc = nullptr, u32 initialReserve = 0);
        void shutdown();

        AssetHandle acquire(const char* id, const AssetType* type);
        AssetHandle acquire(const Container::StringView& id, const AssetType* type);
        void release(AssetHandle handle);

        AssetState getState(AssetHandle handle) const;
        void* getData(AssetHandle handle) const;
        u32 getRefCount(AssetHandle handle) const;

        bool isValid(AssetHandle handle) const;
        Container::StringView getError(AssetHandle handle) const;

    private:
        static constexpr u32 kInvalidIndex = 0xFFFFFFFFu;

        struct Entry {
            // Identity
            AssetId idHash = 0;
            u32 nextHashChain = kInvalidIndex; // collision chain (index into m_entries)

            Container::String id;         // canonical/debug string (also used to disambiguate collisions)
            Container::String lastError;

            const AssetType* type = nullptr;
            AssetState state = AssetState::Unloaded;

            u32 generation = 1;
            u32 refcount = 0;

            void* data = nullptr;

            Entry() = default;
        };

        Memory::Allocator* m_alloc = nullptr;

        Container::Array<Entry> m_entries;
        Container::Array<u32>   m_freeList;

        // hash -> head index into m_entries (collision-safe via nextHashChain)
        Container::HashMap<AssetId, u32> m_hashToHead;

        bool is_handle_valid(AssetHandle h) const;

        // Tracks *worker* load jobs only (decremented on worker after posting finalize).
        // This avoids deadlock: Jobs_Wait doesn't pump main queue.
        struct JobCounter* m_loadCounter = nullptr;
        bool m_shuttingDown = false;

        static void LoadJobThunk(void* user);
        static void FinalizeOnMainThunk(void* user);

        // Helpers
        u32 find_existing_by_idhash(AssetId h, Container::StringView id) const; // returns index or kInvalidIndex
        void unlink_from_hash_chain(u32 entryIndex);

        void kick_load_if_needed(u32 index);
        void destroy_entry(u32 index);

        Container::StringView getDebugName(AssetHandle handle) const;
    };

}

#endif