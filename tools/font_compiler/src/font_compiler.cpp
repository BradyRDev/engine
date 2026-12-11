#include <font_compiler/font_compiler.h>
#include <tool_core/tool_cmd_line.h>

#include "font_types.h"
#include "font_file.h"
#include "font_parser.h"
#include "font_builder.h"
#include "font_endian.h"
#include "parse_dump.h"

#include <cstdio>
#include <cstring>

namespace Font {

    enum class FontDumpLevel : u8 {
        None,
        Summary,
        Detailed,
        Verbose
    };

    struct FontCompileSettings {
        int pixelSize = 32;
        const char* charset = "ascii";
        FontDumpLevel dumpLevel = FontDumpLevel::None;
    };

    static ParseDumpFlags GetParseDumpFlags(FontDumpLevel level) {
        switch(level) {
            case FontDumpLevel::Summary:
                return PARSE_DUMP_SUMMARY;

            case FontDumpLevel::Detailed:
                return PARSE_DUMP_SUMMARY |
                    PARSE_DUMP_TABLES |
                    PARSE_DUMP_METRICS |
                    PARSE_DUMP_GDEF |
                    PARSE_DUMP_GSUB;

            case FontDumpLevel::Verbose:
                return PARSE_DUMP_SUMMARY |
                    PARSE_DUMP_TABLES |
                    PARSE_DUMP_METRICS |
                    PARSE_DUMP_CMAP |
                    PARSE_DUMP_GLYPHS |
                    PARSE_DUMP_GDEF |
                    PARSE_DUMP_GSUB |
                    PARSE_DUMP_GSUB_RULES;

            default:
                return PARSE_DUMP_NONE;
        }
    }

    static bool ParseFontOptions(const Tool::AssetCompileDesc& desc, FontCompileSettings* outSettings) {
        if(outSettings == nullptr || desc.cmdLine == nullptr) {
            return false;
        }

        *outSettings = {};

        const Tool::ToolCmdLine& commandLine = *desc.cmdLine;

        for(int i = 0; i < commandLine.optionCount; ++i) {
            const char* option = commandLine.options[i];

            if(std::strcmp(option, "--size") == 0) {
                if(i + 1 >= commandLine.optionCount) {
                    std::printf("Font error: --size requires a value.\n");
                    return false;
                }

                if(!commandLine.GetOptionInt(
                    "--size",
                    &outSettings->pixelSize)) {
                    std::printf("Font error: --size requires a valid integer.\n");
                    return false;
                }

                if(outSettings->pixelSize <= 0 ||
                    outSettings->pixelSize > 512) {
                    std::printf("Font error: invalid font size. Expected 1-512.\n");
                    return false;
                }

                ++i;
            }
            else if(std::strcmp(option, "--charset") == 0) {
                if(i + 1 >= commandLine.optionCount) {
                    std::printf("Font error: --charset requires a value.\n");
                    return false;
                }

                outSettings->charset = commandLine.GetOptionValue("--charset");

                if(outSettings->charset == nullptr) {
                    std::printf("Font error: --charset requires a value.\n");
                    return false;
                }

                ++i;
            }
            else if(std::strcmp(option, "--dump") == 0) {
                // Default when --dump has no value.
                outSettings->dumpLevel = FontDumpLevel::Summary;

                if(i + 1 < commandLine.optionCount) {
                    const char* value = commandLine.options[i + 1];

                    if(std::strcmp(value, "summary") == 0) {
                        outSettings->dumpLevel = FontDumpLevel::Summary;
                        ++i;
                    }
                    else if(std::strcmp(value, "detailed") == 0) {
                        outSettings->dumpLevel = FontDumpLevel::Detailed;
                        ++i;
                    }
                    else if(std::strcmp(value, "verbose") == 0) {
                        outSettings->dumpLevel = FontDumpLevel::Verbose;
                        ++i;
                    }
                    else if(value[0] != '-') {
                        std::printf("Font error: invalid dump level: %s\n", value);
                        return false;
                    }
                }
            }
            else {
                std::printf("Font error: unknown option: %s\n", option);
                return false;
            }
        }

        return true;
    }

    static bool FontCompiler_Compile(const Tool::AssetCompileDesc& desc) {
        std::printf("War Machine Font Compiler\n");

        FontCompileSettings settings = {};

        if(!ParseFontOptions(desc, &settings))
            return false;

        std::printf("Input:        %s\n", desc.inputPath);
        std::printf("Output:       %s\n", desc.outputPath);
        std::printf("Size:         %d px\n", settings.pixelSize);
        std::printf("Charset:      %s\n", settings.charset);

        FontFile fontFile = {};

        if(!FontFile_Load(desc.inputPath, &fontFile))
            return false;

        ParseResult parseResult = {};

        if(!FontParser_Parse(fontFile, &parseResult)) {
            FontFile_Free(&fontFile);
            return false;
        }

        const ParseDumpFlags pFlags = GetParseDumpFlags(settings.dumpLevel);

        if(pFlags != PARSE_DUMP_NONE) {
            DumpParseResult(fontFile, parseResult, pFlags);
        }

        std::printf("Font parsing succeeded.\n");

        Font::FontBuildDesc buildDesc = {};

        // Temporary configuration for our first build test.
        buildDesc.pixelSize = 32;
        buildDesc.glyphSelection = Font::FontGlyphSelection::Explicit;

        // Basic Latin.
        buildDesc.ranges.push_back({ 0x0020, 0x007E });

        Font::FontAsset fontAsset = {};

        if(!Font::FontBuilder_Build(parseResult.font, buildDesc, &fontAsset)) {
            std::printf("Font build failed.\n");
            return false;
        }

        std::printf("Font build stage completed successfully.\n");

        FontFile_Free(&fontFile);
        return true;
    }

    Tool::AssetCompiler FontCompiler_Create() {
        Tool::AssetCompiler compiler = {};
        compiler.name = "font";
        compiler.Compile = FontCompiler_Compile;
        return compiler;
    }
}