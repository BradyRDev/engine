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

    enum class AssetState : Core::u8 {
        Invalid = 0,
        Unloaded = 1,
        Loading = 2,
        Ready = 3,
        Failed = 4,
        Unloading = 5
    };

    class AssetManager {
    public:
        bool init(Core::Allocator* alloc = nullptr, Core::u32 initialReserve = 0);
        void shutdown();

        AssetHandle acquire(const char* id, const AssetType* type);
        AssetHandle acquire(const Core::StringView& id, const AssetType* type);
        void release(AssetHandle handle);

        AssetState getState(AssetHandle handle) const;
        void* getData(AssetHandle handle) const;
        Core::u32 getRefCount(AssetHandle handle) const;

        bool isValid(AssetHandle handle) const;
        Core::StringView getError(AssetHandle handle) const;

    private:
        static constexpr Core::u32 kInvalidIndex = 0xFFFFFFFFu;

        struct Entry {
            // Identity
            AssetId idHash = 0;
            Core::u32 nextHashChain = kInvalidIndex; // collision chain (index into m_entries)

            Core::String id;         // canonical/debug string (also used to disambiguate collisions)
            Core::String lastError;

            const AssetType* type = nullptr;
            AssetState state = AssetState::Unloaded;

            Core::u32 generation = 1;
            Core::u32 refcount = 0;

            void* data = nullptr;

            Entry() = default;
        };

        Core::Allocator* m_alloc = nullptr;

        Core::Array<Entry> m_entries;
        Core::Array<Core::u32>   m_freeList;

        // hash -> head index into m_entries (collision-safe via nextHashChain)
        Core::HashMap<AssetId, Core::u32> m_hashToHead;

        bool is_handle_valid(AssetHandle h) const;

        // Tracks *worker* load jobs only (decremented on worker after posting finalize).
        // This avoids deadlock: Jobs_Wait doesn't pump main queue.
        struct JobCounter* m_loadCounter = nullptr;
        bool m_shuttingDown = false;

        static void LoadJobThunk(void* user);
        static void FinalizeOnMainThunk(void* user);

        // Helpers
        Core::u32 find_existing_by_idhash(AssetId h, Core::StringView id) const; // returns index or kInvalidIndex
        void unlink_from_hash_chain(Core::u32 entryIndex);

        void kick_load_if_needed(Core::u32 index);
        void destroy_entry(Core::u32 index);

        Core::StringView getDebugName(AssetHandle handle) const;
    };

}

#endif