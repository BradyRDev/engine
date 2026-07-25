#ifndef WM_ASSET_COMPILER_H
#define WM_ASSET_COMPILER_H

namespace WM {
    struct AssetCompileDesc {
        const char* inputPath = nullptr;
        const char* outputPath = nullptr;
        int argc = 0;
        char** argv = nullptr;
    };

    struct AssetCompiler {
        const char* name = nullptr;
        bool (*Compile)(const AssetCompileDesc& desc) = nullptr;
    };
}
#endif