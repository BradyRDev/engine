#include <font_compiler/font_compiler.h>
#include <tool_core/tool_cmd_line.h>

#include "font_types.h"
#include "font_file.h"
#include "font_parser.h"
#include "font_endian.h"

#include "maxp_table.h"
#include "cmap_table.h"
#include "loca_table.h"
#include "glyf_table.h"


#include <cstdio>
#include <cstring>

namespace Font {

    struct FontCompileSettings {
        int pixelSize = 32;
        const char* charset = "ascii";
        bool dumpParsing = false;
    };

    static void DumpParseResult(const FontFile& fontFile, const ParseResult& result) {
        const OffsetTable& offsetTable = result.offsetTable;
        const HeadTable& headTable = result.head;
        const MaxpTable& maxpTable = result.maxp;

        const u64 locaEntryCount = static_cast<u64>(maxpTable.numGlyphs) + 1ull;
        const u64 locaEntrySize = headTable.indexToLocFormat == 0 ? 2ull : 4ull;
        const u64 expectedLocaSize = locaEntryCount * locaEntrySize;

        std::printf("\nFont Parse Dump\n");
        std::printf("================\n");

        std::printf("FileSize:     %llu bytes\n", static_cast<unsigned long long>(fontFile.size));

        std::printf("\nSFNT Header\n");
        std::printf("-----------\n");
        std::printf("Type:         %s\n", FontType_ToString(result.type));
        std::printf("ScalerType:   0x%08X\n", offsetTable.scalerType);
        std::printf("Tables:       %u\n", offsetTable.numTables);
        std::printf("SearchRange:  %u\n", offsetTable.searchRange);
        std::printf("EntrySelect:  %u\n", offsetTable.entrySelector);
        std::printf("RangeShift:   %u\n", offsetTable.rangeShift);

        std::printf("\nTable Directory\n");
        std::printf("---------------\n");

        for(u32 i = 0; i < result.tableCount; ++i) {
            const TableRecord& record = result.tables[i];

            char tag[5] = {};
            FontTag_ToString(record.tag, tag);

            std::printf(
                "%-4s  Offset: %-8u  Length: %-8u  Checksum: 0x%08X\n",
                tag,
                record.offset,
                record.length,
                record.checksum);
        }

        std::printf("\nHEAD Table\n");
        std::printf("----------\n");
        std::printf("Version:          %.4f\n", Fixed16_16ToDouble(headTable.version));
        std::printf("FontRevision:     %.4f\n", Fixed16_16ToDouble(headTable.fontRevision));
        std::printf("MagicNumber:      0x%08X\n", headTable.magicNumber);
        std::printf("Flags:            0x%04X\n", headTable.flags);
        std::printf("UnitsPerEm:       %u\n", headTable.unitsPerEm);
        std::printf("Bounds:           (%d, %d) to (%d, %d)\n", headTable.xMin, headTable.yMin, headTable.xMax, headTable.yMax);
        std::printf("MacStyle:         0x%04X\n", headTable.macStyle);
        std::printf("LowestRecPPEM:    %u\n", headTable.lowestRecPPEM);
        std::printf("DirectionHint:    %d\n", headTable.fontDirectionHint);
        std::printf("IndexToLocFormat: %d (%s offsets)\n", headTable.indexToLocFormat, headTable.indexToLocFormat == 0 ? "16-bit" : "32-bit");
        std::printf("GlyphDataFormat:  %d\n", headTable.glyphDataFormat);

        std::printf("\nMAXP Table\n");
        std::printf("----------\n");
        std::printf("Version:          %s\n", MaxpVersion_ToString(maxpTable.parsedVersion));
        std::printf("GlyphCount:       %u\n", maxpTable.numGlyphs);

        std::printf("\nCMAP Table\n");
        std::printf("----------\n");
        std::printf("Version:          %u\n", result.cmap.version);
        std::printf("EncodingRecords:  %llu\n", static_cast<unsigned long long>(result.cmap.encodingRecords.size()));
        std::printf("SelectedRecord:   %u\n", result.cmap.selectedRecordIndex);
        std::printf("SelectedFormat:   %u\n", result.cmap.selectedFormat);
        std::printf("Mappings:         %llu\n", static_cast<unsigned long long>(result.cmap.mappings.size()));

        for(u32 i = 0;
            i < result.cmap.encodingRecords.size();
            ++i) {
            const CmapEncodingRecord& record = result.cmap.encodingRecords[i];

            std::printf(
                "[%2u] Platform=%u Encoding=%u Offset=%u Format=%u\n",
                i,
                record.platformId,
                record.encodingId,
                record.offset,
                record.format);
        }

        constexpr u32 testCodePoints[] = {
            0x0020,
            0x0041,
            0x0042,
            0x0043,
            0x0061,
            0x0062,
            0x0063
        };

        std::printf("\nCMAP Lookup Test\n");
        std::printf("----------------\n");

        for(u32 codePoint : testCodePoints) {
            u32 glyphIndex = 0;

            if(CmapTable_FindGlyph(result.cmap, codePoint, &glyphIndex)) {
                std::printf("U+%04X -> Glyph %u\n", codePoint, glyphIndex);
            }
            else {
                std::printf("U+%04X -> Missing\n", codePoint);
            }
        }

        std::printf("\nHHEA Table\n");
        std::printf("----------\n");
        std::printf("Version:             %.4f\n", Fixed16_16ToDouble(result.hhea.version));
        std::printf("Ascender:            %d\n", result.hhea.ascender);
        std::printf("Descender:           %d\n", result.hhea.descender);
        std::printf("LineGap:             %d\n", result.hhea.lineGap);
        std::printf("AdvanceWidthMax:     %u\n", result.hhea.advanceWidthMax);
        std::printf("MinLeftSideBearing:  %d\n", result.hhea.minLeftSideBearing);
        std::printf("MinRightSideBearing: %d\n", result.hhea.minRightSideBearing);
        std::printf("XMaxExtent:          %d\n", result.hhea.xMaxExtent);
        std::printf("CaretSlopeRise:      %d\n", result.hhea.caretSlopeRise);
        std::printf("CaretSlopeRun:       %d\n", result.hhea.caretSlopeRun);
        std::printf("CaretOffset:         %d\n", result.hhea.caretOffset);
        std::printf("NumberOfHMetrics:    %u\n", result.hhea.numberOfHMetrics);

        std::printf("\nHMTX Table\n");
        std::printf("----------\n");

        const u32 glyphCount = result.maxp.numGlyphs;
        const u32 horizontalMetricCount = result.hhea.numberOfHMetrics;
        const u32 compressedMetricCount = glyphCount - horizontalMetricCount;

        std::printf("GlyphMetrics:       %llu\n", static_cast<unsigned long long>(result.hmtx.metrics.size()));
        std::printf("FullMetrics:        %u\n", horizontalMetricCount);
        std::printf("CompressedMetrics:  %u\n", compressedMetricCount);

        std::printf("\nFirst Horizontal Metrics\n");
        std::printf("------------------------\n");

        const u32 firstMetricCount = glyphCount < 10 ? glyphCount : 10u;

        for(u32 glyphIndex = 0; glyphIndex < firstMetricCount; ++glyphIndex) {
            const HorizontalMetric& metric = result.hmtx.metrics[glyphIndex];
            std::printf("Glyph %4u  Advance=%5u  LSB=%6d\n", glyphIndex, metric.advanceWidth, metric.leftSideBearing);
        }

        if(compressedMetricCount > 0) {
            std::printf("\nHMTX Compression Boundary\n");
            std::printf("-------------------------\n");

            const u32 firstCompressedGlyph = horizontalMetricCount;
            const u32 firstGlyphToPrint = firstCompressedGlyph > 2 ? firstCompressedGlyph - 2 : 0;
            const u32 lastGlyphToPrint = firstCompressedGlyph + 3 < glyphCount ? firstCompressedGlyph + 3 : glyphCount;

            for(u32 glyphIndex = firstGlyphToPrint; glyphIndex < lastGlyphToPrint; ++glyphIndex) {
                const HorizontalMetric& metric = result.hmtx.metrics[glyphIndex];

                std::printf(
                    "Glyph %4u  Advance=%5u  LSB=%6d  %s\n",
                    glyphIndex,
                    metric.advanceWidth,
                    metric.leftSideBearing,
                    glyphIndex >= firstCompressedGlyph
                    ? "(compressed)"
                    : "");
            }
        }

        std::printf("\nLOCA Table\n");
        std::printf("----------\n");
        std::printf("Entries:          %llu\n", static_cast<unsigned long long>(locaEntryCount));
        std::printf("EntrySize:        %llu bytes\n", static_cast<unsigned long long>(locaEntrySize));
        std::printf("ExpectedSize:     %llu bytes\n", static_cast<unsigned long long>(expectedLocaSize));

        const TableRecord* locaRecord = FindTable(result, kTagLoca);

        if(locaRecord != nullptr) {
            std::printf("ActualSize:       %u bytes\n", locaRecord->length);
        }

        std::printf("ParsedOffsets:    %llu\n", static_cast<unsigned long long>(result.loca.offsets.size()));

        std::printf("\nFirst Glyph Offsets\n");
        std::printf("-------------------\n");

        const u32 offsetCount = result.loca.offsets.size() < 16 ? static_cast<u32>(result.loca.offsets.size()) : 16u;

        for(u32 i = 0; i < offsetCount; ++i) {
            std::printf("[%4u] %8u\n", i, result.loca.offsets[i]);
        }

        std::printf("\nFirst Glyph Ranges\n");
        std::printf("------------------\n");

        const u32 glyphRangeCount = maxpTable.numGlyphs < 16 ? maxpTable.numGlyphs : 16u;

        for(u32 glyphIndex = 0; glyphIndex < glyphRangeCount; ++glyphIndex) {
            u32 offset = 0;
            u32 length = 0;

            if(LocaTable_GetGlyphRange(result.loca, glyphIndex, &offset, &length)) {
                std::printf("Glyph %4u  Offset=%8u  Length=%6u\n", glyphIndex, offset, length);
            }
        }

        std::printf("\nFirst Glyph Headers\n");
        std::printf("-------------------\n");

        u32 printedGlyphs = 0;

        for(u32 glyphIndex = 0; glyphIndex < maxpTable.numGlyphs && printedGlyphs < 10; ++glyphIndex) {
            const GlyphHeader* header = nullptr;

            if(!GlyfTable_GetGlyphHeader(result.glyf, glyphIndex, &header)) {
                continue;
            }

            std::printf(
                "Glyph %u: Contours=%d Bounds=(%d, %d)-(%d, %d)\n",
                glyphIndex,
                header->numContours,
                header->xMin,
                header->yMin,
                header->xMax,
                header->yMax);

            ++printedGlyphs;
        }

        std::printf("\n");
    }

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
            else if(std::strcmp(option, "--dump") == 0) {
                outSettings->dumpParsing = true;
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

        if(settings.dumpParsing) {
            DumpParseResult(fontFile, parseResult);
        }

        std::printf("Font parsing succeeded.\n");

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