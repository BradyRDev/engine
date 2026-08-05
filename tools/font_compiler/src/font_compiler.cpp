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

    static void DumpSimpleGlyphEdgeCases(const ParseResult& result) {
        static constexpr u32 kMaxResultsPerCase = 5;

        u32 consecutiveOffCurveCount = 0;
        u32 offCurveEndpointCount = 0;
        u32 singlePointContourCount = 0;

        std::printf("\nSimple Glyph Edge Cases\n");
        std::printf("-----------------------\n");

        std::printf("\nConsecutive Off-Curve Points\n");
        std::printf("----------------------------\n");

        for(u32 glyphIndex = 0; glyphIndex < result.glyf.simpleGlyphs.size() && consecutiveOffCurveCount < kMaxResultsPerCase; ++glyphIndex) {
            const GlyphHeader& header =
                result.glyf.headers[glyphIndex];

            if(header.numContours <= 0) {
                continue;
            }

            const SimpleGlyph& glyph =
                result.glyf.simpleGlyphs[glyphIndex];

            u32 contourStart = 0;

            for(u32 contourIndex = 0;
                contourIndex < glyph.contourEndPoints.size() &&
                consecutiveOffCurveCount < kMaxResultsPerCase;
                ++contourIndex) {
                const u32 contourEnd =
                    glyph.contourEndPoints[contourIndex];

                const u32 contourPointCount =
                    contourEnd - contourStart + 1u;

                if(contourPointCount >= 2) {
                    for(u32 pointIndex = contourStart;
                        pointIndex <= contourEnd;
                        ++pointIndex) {
                        const u32 nextPointIndex =
                            pointIndex == contourEnd
                            ? contourStart
                            : pointIndex + 1u;

                        const GlyphPoint& point =
                            glyph.points[pointIndex];

                        const GlyphPoint& nextPoint =
                            glyph.points[nextPointIndex];

                        if(!point.onCurve &&
                            !nextPoint.onCurve) {
                            const f32 midpointX =
                                (static_cast<f32>(point.x) +
                                    static_cast<f32>(nextPoint.x)) *
                                0.5f;

                            const f32 midpointY =
                                (static_cast<f32>(point.y) +
                                    static_cast<f32>(nextPoint.y)) *
                                0.5f;

                            std::printf(
                                "Glyph %4u  Contour %2u  "
                                "Points %4u-%4u  "
                                "Midpoint=(%7.1f, %7.1f)\n",
                                glyphIndex,
                                contourIndex,
                                pointIndex,
                                nextPointIndex,
                                midpointX,
                                midpointY);

                            ++consecutiveOffCurveCount;
                            break;
                        }
                    }
                }

                contourStart =
                    contourEnd + 1u;
            }
        }

        if(consecutiveOffCurveCount == 0) {
            std::printf("Not found.\n");
        }

        std::printf("\nOff-Curve Contour Endpoints\n");
        std::printf("---------------------------\n");

        for(u32 glyphIndex = 0;
            glyphIndex < result.glyf.simpleGlyphs.size() &&
            offCurveEndpointCount < kMaxResultsPerCase;
            ++glyphIndex) {
            const GlyphHeader& header =
                result.glyf.headers[glyphIndex];

            if(header.numContours <= 0) {
                continue;
            }

            const SimpleGlyph& glyph =
                result.glyf.simpleGlyphs[glyphIndex];

            u32 contourStart = 0;

            for(u32 contourIndex = 0;
                contourIndex < glyph.contourEndPoints.size() &&
                offCurveEndpointCount < kMaxResultsPerCase;
                ++contourIndex) {
                const u32 contourEnd =
                    glyph.contourEndPoints[contourIndex];

                const GlyphPoint& firstPoint =
                    glyph.points[contourStart];

                const GlyphPoint& lastPoint =
                    glyph.points[contourEnd];

                if(!firstPoint.onCurve &&
                    !lastPoint.onCurve) {
                    const f32 midpointX =
                        (static_cast<f32>(firstPoint.x) +
                            static_cast<f32>(lastPoint.x)) *
                        0.5f;

                    const f32 midpointY =
                        (static_cast<f32>(firstPoint.y) +
                            static_cast<f32>(lastPoint.y)) *
                        0.5f;

                    std::printf(
                        "Glyph %4u  Contour %2u  "
                        "Points %4u-%4u  "
                        "StartMidpoint=(%7.1f, %7.1f)\n",
                        glyphIndex,
                        contourIndex,
                        contourStart,
                        contourEnd,
                        midpointX,
                        midpointY);

                    ++offCurveEndpointCount;
                }

                contourStart =
                    contourEnd + 1u;
            }
        }

        if(offCurveEndpointCount == 0) {
            std::printf("Not found.\n");
        }

        std::printf("\nSingle-Point Contours\n");
        std::printf("---------------------\n");

        for(u32 glyphIndex = 0;
            glyphIndex < result.glyf.simpleGlyphs.size() &&
            singlePointContourCount < kMaxResultsPerCase;
            ++glyphIndex) {
            const GlyphHeader& header =
                result.glyf.headers[glyphIndex];

            if(header.numContours <= 0) {
                continue;
            }

            const SimpleGlyph& glyph =
                result.glyf.simpleGlyphs[glyphIndex];

            u32 contourStart = 0;

            for(u32 contourIndex = 0;
                contourIndex < glyph.contourEndPoints.size() &&
                singlePointContourCount < kMaxResultsPerCase;
                ++contourIndex) {
                const u32 contourEnd =
                    glyph.contourEndPoints[contourIndex];

                const u32 contourPointCount =
                    contourEnd - contourStart + 1u;

                if(contourPointCount == 1) {
                    const GlyphPoint& point =
                        glyph.points[contourStart];

                    std::printf(
                        "Glyph %4u  Contour %2u  "
                        "Point %4u=(%d, %d) %s  "
                        "Segments=%u\n",
                        glyphIndex,
                        contourIndex,
                        contourStart,
                        point.x,
                        point.y,
                        point.onCurve
                        ? "on-curve"
                        : "off-curve",
                        glyph.contours[contourIndex].segmentCount);

                    ++singlePointContourCount;
                }

                contourStart =
                    contourEnd + 1u;
            }
        }

        if(singlePointContourCount == 0) {
            std::printf("Not found.\n");
        }
    }

    static void DumpSimpleGlyph(
        const ParseResult& result,
        u32 glyphIndex) {
        const SimpleGlyph* glyph = nullptr;

        if(!GlyfTable_GetSimpleGlyph(
            result.glyf,
            glyphIndex,
            &glyph)) {
            std::printf(
                "\nGlyph %u is not a parsed simple glyph.\n",
                glyphIndex);

            return;
        }

        std::printf(
            "\nSimple Glyph Test: Glyph %u\n",
            glyphIndex);

        // Existing raw-point and segment dump...
    }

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
            u32 glyphIndex = 7;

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

        u32 glyphIndex = 0;

        if(CmapTable_FindGlyph(result.cmap, 0x00E9, &glyphIndex)) {
            const SimpleGlyph* glyph = nullptr;
            const CompositeGlyph* glyphC = nullptr;

            /*
            if(GlyfTable_GetSimpleGlyph(result.glyf, glyphIndex, &glyph)) {
                std::printf("\nSimple Glyph Test\n");
                std::printf("----------------------\n");
                std::printf("GlyphIndex:  %u\n", glyphIndex);
                std::printf("Contours:    %llu\n", static_cast<unsigned long long>(glyph->contourEndPoints.size()));
                std::printf("Points:      %llu\n", static_cast<unsigned long long>(glyph->points.size()));

                u32 contourStart = 0;

                for(u32 contourIndex = 0; contourIndex < glyph->contourEndPoints.size(); ++contourIndex) {
                    const u32 contourEnd = glyph->contourEndPoints[contourIndex];

                    std::printf("\nContour %u: Points %u-%u\n", contourIndex, contourStart, contourEnd);

                    for(u32 pointIndex = contourStart; pointIndex <= contourEnd; ++pointIndex) {
                        const GlyphPoint& point = glyph->points[pointIndex];

                        std::printf(
                            "[%3u] (%6d, %6d) %s\n",
                            pointIndex,
                            point.x,
                            point.y,
                            point.onCurve
                            ? "on-curve"
                            : "off-curve");
                    }

                    contourStart = contourEnd + 1u;
                }

                std::printf("\nOutline Segments\n");
                std::printf("----------------\n");

                for(u32 contourIndex = 0; contourIndex < glyph->contours.size(); ++contourIndex) {
                    const GlyphContour& contour = glyph->contours[contourIndex];

                    std::printf(
                        "\nContour %u: FirstSegment=%u SegmentCount=%u\n",
                        contourIndex,
                        contour.firstSegment,
                        contour.segmentCount);

                    for(u32 localSegmentIndex = 0; localSegmentIndex < contour.segmentCount; ++localSegmentIndex) {
                        const u32 segmentIndex = contour.firstSegment + localSegmentIndex;

                        const GlyphSegment& segment = glyph->segments[segmentIndex];

                        if(segment.type == GlyphSegmentType::Line) {
                            std::printf(
                                "[%3u] Line       "
                                "(%7.1f, %7.1f) -> "
                                "(%7.1f, %7.1f)\n",
                                segmentIndex,
                                segment.start.x,
                                segment.start.y,
                                segment.end.x,
                                segment.end.y);
                        }
                        else {
                            std::printf(
                                "[%3u] Quadratic  "
                                "(%7.1f, %7.1f) -> "
                                "C(%7.1f, %7.1f) -> "
                                "(%7.1f, %7.1f)\n",
                                segmentIndex,
                                segment.start.x,
                                segment.start.y,
                                segment.control.x,
                                segment.control.y,
                                segment.end.x,
                                segment.end.y);
                        }
                    }
                }
            }*/

            if(GlyfTable_GetCompositeGlyph(result.glyf, glyphIndex, &glyphC)) {
                std::printf("\nComposite Glyph Test: U+00E9\n");
                std::printf("----------------------------\n");
                std::printf("GlyphIndex:  %u\n", glyphIndex);

                std::printf("Components:  %llu\n", static_cast<unsigned long long>(glyphC->components.size()));

                for(u32 i = 0; i < glyphC->components.size(); ++i) {
                    const CompositeGlyphComponent& component = glyphC->components[i];

                    std::printf(
                        "[%u] Glyph=%u "
                        "Transform=[%.4f %.4f; %.4f %.4f] "
                        "Translate=(%.1f, %.1f) "
                        "Flags=0x%04X\n",
                        i,
                        component.glyphIndex,
                        component.transform.xx,
                        component.transform.xy,
                        component.transform.yx,
                        component.transform.yy,
                        component.transform.dx,
                        component.transform.dy,
                        component.flags);
                }
            }
        }

        DumpSimpleGlyphEdgeCases(result);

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