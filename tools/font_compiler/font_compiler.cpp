#include "font_compiler.h"
#include "font_file.h"
#include "font_parser.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace WM {
    struct FontCompileSettings {
        int pixelSize = 32;
        const char* charset = "ascii";
    };

    static bool ParseFontOptions(const AssetCompileDesc& desc, FontCompileSettings* outSettings) {
        if(!outSettings)
            return false;

        *outSettings = {};
        outSettings->pixelSize = 32;
        outSettings->charset = "ascii";

        for(int i = 0; i < desc.argc; ++i) {
            const char* arg = desc.argv[i];

            if(std::strcmp(arg, "--size") == 0) {
                if(i + 1 >= desc.argc) {
                    std::printf("Font error: --size requires a value.\n");
                    return false;
                }

                outSettings->pixelSize = std::atoi(desc.argv[++i]);

                if(outSettings->pixelSize <= 0 || outSettings->pixelSize > 512) {
                    std::printf("Font error: invalid font size. Expected 1-512.\n");
                    return false;
                }
            }
            else if(std::strcmp(arg, "--charset") == 0) {
                if(i + 1 >= desc.argc) {
                    std::printf("Font error: --charset requires a value.\n");
                    return false;
                }

                outSettings->charset = desc.argv[++i];
            }
            else {
                std::printf("Font error: unknown option: %s\n", arg);
                return false;
            }
        }

        return true;
    }

    static bool FontCompiler_Compile(const AssetCompileDesc& desc) {
        std::printf("War Machine Font Compiler\n");

        FontCompileSettings settings = {};

        if(!ParseFontOptions(desc, &settings))
            return false;

        FontFile fontFile = {};

        if(!FontFile_Load(desc.inputPath, &fontFile))
            return false;

        FontParseResult parseResult = {};

        if(!FontParser_Parse(fontFile, &parseResult)) {
            FontFile_Free(&fontFile);
            return false;
        }

        const FontOffsetTable& table = parseResult.offsetTable;

        std::printf("Input:        %s\n", desc.inputPath);
        std::printf("Output:       %s\n", desc.outputPath);
        std::printf("Size:         %d px\n", settings.pixelSize);
        std::printf("Charset:      %s\n", settings.charset);
        std::printf("FileSize:     %llu bytes\n", (unsigned long long)fontFile.size);
        std::printf("\nSFNT Header\n");
        std::printf("Type:         %s\n", FontType_ToString(parseResult.type));
        std::printf("ScalerType:   0x%08X\n", table.scalerType);
        std::printf("Tables:       %u\n", table.numTables);
        std::printf("SearchRange:  %u\n", table.searchRange);
        std::printf("EntrySelect:  %u\n", table.entrySelector);
        std::printf("RangeShift:   %u\n", table.rangeShift);
        std::printf("\nTable Directory\n");

        for(uint32_t i = 0; i < parseResult.tableCount; ++i) {
            const FontTableRecord& record = parseResult.tables[i];

            char tag[5] = {};
            FontTag_ToString(record.tag, tag);

            std::printf(
                "%-4s  Offset: %-8u  Length: %-8u Checksum: 0x%08X\n",
                tag,
                record.offset,
                record.length,
                record.checksum);
        }

        std::printf("\nValidation succeeded.\n");
        

        FontFile_Free(&fontFile);

        return true;
    }

    AssetCompiler FontCompiler_Create() {
        AssetCompiler compiler = {};
        compiler.name = "font";
        compiler.Compile = FontCompiler_Compile;
        return compiler;
    }
}