#include <tool_core/tool_cmd_line.h>
#include <tool_core/tool_asset_compiler.h>
#include <font_compiler/font_compiler.h>

#include <cstdio>
#include <cstring>

int main(int argc, char** argv) {
    Tool::ToolCmdLine cmd;

    if(!Tool::ToolCmdLine_Create(&cmd, argc, argv)) {
        Tool::ToolCmdLine_PrintUsage();
        return 1;
    }

    Tool::AssetCompiler compilers[] = {
        Font::FontCompiler_Create(),
    };

    for(const Tool::AssetCompiler& compiler : compilers) {
        if(std::strcmp(compiler.name, cmd.compilerName) == 0) {
            Tool::AssetCompileDesc desc = {};

            desc.inputPath = cmd.inputPath;
            desc.outputPath = cmd.outputPath;
            desc.cmdLine = &cmd;

            return compiler.Compile(desc) ? 0 : 1;
        }
    }

    std::printf("Unknown asset compiler: %s\n", cmd.compilerName);

    Tool::ToolCmdLine_PrintUsage();

    return 1;
}
//C:\Users\myhy1\source\Game Engine\engine\out\build\x64-debug\bin\tools
//wm_assetc font "C:\Users\myhy1\source\Game Engine\engine\assets\fonts\arial.ttf" test.wmfont --size 32 --dump summary