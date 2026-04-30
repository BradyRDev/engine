#ifndef ENGINE_ASSET_TYPE_H_
#define ENGINE_ASSET_TYPE_H_

#include <engine_core/string_view.h>
#include <engine_core/string.h>
#include <engine_core/array.h>

#include <engine_asset/asset_handle.h>

namespace ENGINE {

    struct AssetManager;

    struct AssetLoadContext {
        AssetManager* manager;
        Allocator* alloc;
    };

    struct AssetType {

        const char* name;

        bool (*Load)(
            const StringView& id,
            AssetLoadContext& ctx,
            void** outData,
            String& outError,
            Array<AssetHandle>& outDependencies
            );

        void (*Unload)(void* data, Allocator* alloc);
    };

}

#endif