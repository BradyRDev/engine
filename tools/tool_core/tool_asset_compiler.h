#ifndef TOOL_ASSET_COMPILER_H
#define TOOL_ASSET_COMPILER_H

#include <tool_core/tool_cmd_line.h>

namespace Tool {
    struct AssetCompileDesc {
        const char* inputPath = nullptr;
        const char* outputPath = nullptr;
        
        const ToolCmdLine* cmdLine = nullptr;
    };

    struct AssetCompiler {
        const char* name = nullptr;
        bool (*Compile)(const AssetCompileDesc& desc) = nullptr;
    };

    bool ToolAssetCompiler_Run(const ToolCmdLine& cmdLine);
}
#endif