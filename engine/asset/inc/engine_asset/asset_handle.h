#ifndef ENGINE_ASSET_STATE_H_
#define ENGINE_ASSET_STATE_H_

#include <engine_core/types.h>
#include <engine_core/string_view.h>

namespace ENGINE {

    using AssetId = u64;

    // Computes xxHash64 over the bytes of the StringView.
    // Seed can be 0 for deterministic engine-wide IDs.
    AssetId AssetId_FromString(StringView s, u64 seed = 0);

    struct AssetHandle {
        u32 index = 0xFFFFFFFFu;
        u32 generation = 0;

        bool isValid() const { return index != 0xFFFFFFFFu; }
        static AssetHandle Invalid() { return {}; }
    };

}

#endif