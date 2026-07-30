#include <font_compiler/font_compiler.h>
#include <tool_core/tool_cmd_line.h>

#include "font_types.h"
#include "font_file.h"
#include "font_parser.h"
#include "font_endian.h"

#include <cstdio>
#include <cstring>

namespace Font {

    struct FontCompileSettings {
        int pixelSize = 32;
        const char* charset = "ascii";
    };

    static bool ParseFontOptions(const Tool::AssetCompileDesc& desc, FontCompileSettings* outSettings) {
        if(outSettings == nullptr || desc.cmdLine == nullptr) {
            return false;
        }

        *outSettings = {};
        outSettings->pixelSize = 32;
        outSettings->charset = "ascii";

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

        FontFile fontFile = {};

        if(!FontFile_Load(desc.inputPath, &fontFile))
            return false;

        FontParseResult parseResult = {};

        if(!FontParser_Parse(fontFile, &parseResult)) {
            FontFile_Free(&fontFile);
            return false;
        }

        const FontOffsetTable& offsetTable = parseResult.offsetTable;
        const FontHeadTable& headTable = parseResult.head;
        const FontMaxpTable& maxpTable = parseResult.maxp;
        const uint64_t locaEntryCount = static_cast<uint64_t>(maxpTable.numGlyphs) + 1ull;
        const uint64_t locaEntrySize = headTable.indexToLocFormat == 0 ? 2ull : 4ull;

        const uint64_t expectedLocaSize = locaEntryCount * locaEntrySize;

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

        std::printf("\nHEAD Table\n");
        std::printf("Version:          %.4f\n", Fixed16_16ToDouble(headTable.version));
        std::printf("FontRevision:     %.4f\n", Fixed16_16ToDouble(headTable.fontRevision));
        std::printf("MagicNumber:      0x%08X\n", headTable.magicNumber);
        std::printf("Flags:            0x%04X\n", headTable.flags);
        std::printf("UnitsPerEm:       %u\n", headTable.unitsPerEm);
        std::printf("Bounds:           (%d, %d) to (%d, %d)\n",
            headTable.xMin,
            headTable.yMin,
            headTable.xMax,
            headTable.yMax);

        std::printf("MacStyle:         0x%04X\n", headTable.macStyle);
        std::printf("LowestRecPPEM:    %u\n", headTable.lowestRecPPEM);
        std::printf("DirectionHint:    %d\n", headTable.fontDirectionHint);
        std::printf("IndexToLocFormat: %d (%s offsets)\n", 
            headTable.indexToLocFormat, 
            headTable.indexToLocFormat == 0
            ? "16-bit"
            : "32-bit");

        std::printf("GlyphDataFormat:  %d\n", headTable.glyphDataFormat);

        std::printf("\nMAXP Table\n");
        std::printf("Version:          %s\n", FontMaxpVersion_ToString(maxpTable.parsedVersion));
        std::printf("GlyphCount:       %u\n", maxpTable.numGlyphs);

        std::printf("\nLOCA Table\n");
        std::printf("Entries:          %llu\n", static_cast<unsigned long long>(locaEntryCount));
        std::printf("EntrySize:        %llu bytes\n", static_cast<unsigned long long>(locaEntrySize));
        std::printf("ExpectedSize:     %llu bytes\n", static_cast<unsigned long long>(expectedLocaSize));
        std::printf("ActualSize:       %u bytes\n", parseResult.locaRecord.length);

        std::printf("ParsedOffsets:    %llu\n", static_cast<unsigned long long>(parseResult.loca.offsets.size()));
        std::printf("\nFirst Glyph Offsets\n");

        const uint32_t count = parseResult.loca.offsets.size() < 16 ? static_cast<uint32_t>(parseResult.loca.offsets.size()) : 16u;

        for(uint32_t i = 0; i < count; ++i) {
            std::printf("[%4u] %8u\n", i, parseResult.loca.offsets[i]);
        }

        std::printf("\nFirst Glyph Ranges\n");

        const uint32_t glyphCount = maxpTable.numGlyphs < 16 ? maxpTable.numGlyphs : 16u;

        for(uint32_t i = 0; i < glyphCount; ++i) {
            uint32_t offset = 0;
            uint32_t length = 0;

            if(FontLocaTable_GetGlyphRange(parseResult.loca, i, &offset, &length)) {
                std::printf("Glyph %4u  Offset=%8u  Length=%6u\n", i, offset, length);
            }
        }

        std::printf("\nValidation succeeded.\n");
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