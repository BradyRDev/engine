#ifndef ENGINE_ASSET_STATE_H_
#define ENGINE_ASSET_STATE_H_

#include <core/types.h>
#include <core/string_view.h>

namespace ENGINE {

    using AssetId = Core::u64;

    // Computes xxHash64 over the bytes of the StringView.
    // Seed can be 0 for deterministic engine-wide IDs.
    AssetId AssetId_FromString(Core::StringView s, Core::u64 seed = 0);

    struct AssetHandle {
        Core::u32 index = 0xFFFFFFFFu;
        Core::u32 generation = 0;

        bool isValid() const { return index != 0xFFFFFFFFu; }
        static AssetHandle Invalid() { return {}; }
    };

}

#endif