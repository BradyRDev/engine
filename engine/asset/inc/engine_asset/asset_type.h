#ifndef ENGINE_ASSET_TYPE_H_
#define ENGINE_ASSET_TYPE_H_

#include <core/string_view.h>
#include <core/string.h>
#include <core/array.h>

#include <engine_asset/asset_handle.h>

namespace ENGINE {

    struct AssetManager;

    struct AssetLoadContext {
        AssetManager* manager;
        Memory::Allocator* alloc;
    };

    struct AssetType {

        const char* name;

        bool (*Load)(
            const Container::StringView& id,
            AssetLoadContext& ctx,
            void** outData,
            Container::String& outError,
            Container::Array<AssetHandle>& outDependencies
            );

        void (*Unload)(void* data, Memory::Allocator* alloc);
    };
}

#endif