#include "../font_compiler/font_compiler.h"
#include <core/memory.h>
#include <core/heap_allocator.h>

#include <cstdio>
#include <cstring>

int main(int argc, char** argv) {

    if(argc < 4) {
        std::printf("War Machine Asset Compiler\n");
        std::printf("Usage:\n");
        std::printf("  wm_assetc font <input> <output> [options]\n");
        return 1;
    }

    const char* compilerName = argv[1];
    const char* inputPath = argv[2];
    const char* outputPath = argv[3];

    WM::AssetCompiler compilers[] =
    {
        WM::FontCompiler_Create(),
    };

    for(WM::AssetCompiler& compiler : compilers) {
        if(std::strcmp(compiler.name, compilerName) == 0) {
            WM::AssetCompileDesc desc = {};
            desc.inputPath = inputPath;
            desc.outputPath = outputPath;
            desc.argc = argc - 4;
            desc.argv = argv + 4;

            return compiler.Compile(desc) ? 0 : 1;
        }
    }

    std::printf("Unknown compiler: %s\n", compilerName);
    return 1;
}