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

        for(u32 glyphIndex = 0; glyphIndex < result.font.glyf.simpleGlyphs.size() && consecutiveOffCurveCount < kMaxResultsPerCase; ++glyphIndex) {
            const GlyphHeader& header =
                result.font.glyf.headers[glyphIndex];

            if(header.numContours <= 0) {
                continue;
            }

            const SimpleGlyph& glyph =
                result.font.glyf.simpleGlyphs[glyphIndex];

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
            glyphIndex < result.font.glyf.simpleGlyphs.size() &&
            offCurveEndpointCount < kMaxResultsPerCase;
            ++glyphIndex) {
            const GlyphHeader& header =
                result.font.glyf.headers[glyphIndex];

            if(header.numContours <= 0) {
                continue;
            }

            const SimpleGlyph& glyph =
                result.font.glyf.simpleGlyphs[glyphIndex];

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
            glyphIndex < result.font.glyf.simpleGlyphs.size() &&
            singlePointContourCount < kMaxResultsPerCase;
            ++glyphIndex) {
            const GlyphHeader& header =
                result.font.glyf.headers[glyphIndex];

            if(header.numContours <= 0) {
                continue;
            }

            const SimpleGlyph& glyph =
                result.font.glyf.simpleGlyphs[glyphIndex];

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
                        glyph.outline.contours[contourIndex].segmentCount);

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

    static void DumpSimpleGlyph(const ParseResult& result, u32 glyphIndex) {
        const SimpleGlyph* glyph = nullptr;

        if(!GlyfTable_GetSimpleGlyph(
            result.font.glyf,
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

    static void DumpCompositeGlyphEdgeCases(const ParseResult& result) {
        static constexpr u32 kMaxResultsPerCase = 5;

        u32 nestedCount = 0;
        u32 uniformScaleCount = 0;
        u32 xyScaleCount = 0;
        u32 twoByTwoCount = 0;

        std::printf("\nComposite Glyph Edge Cases\n");
        std::printf("--------------------------\n");

        std::printf("\nNested Composites\n");
        std::printf("-----------------\n");

        for(u32 glyphIndex = 0;
            glyphIndex < result.font.glyf.compositeGlyphs.size() &&
            nestedCount < kMaxResultsPerCase;
            ++glyphIndex) {
            const GlyphHeader& header =
                result.font.glyf.headers[glyphIndex];

            if(header.numContours >= 0) {
                continue;
            }

            const CompositeGlyph& glyph =
                result.font.glyf.compositeGlyphs[glyphIndex];

            for(u32 componentIndex = 0;
                componentIndex < glyph.components.size();
                ++componentIndex) {
                const CompositeGlyphComponent& component =
                    glyph.components[componentIndex];

                if(component.glyphIndex >=
                    result.font.glyf.headers.size()) {
                    continue;
                }

                const GlyphHeader& componentHeader =
                    result.font.glyf.headers[
                        component.glyphIndex];

                if(componentHeader.numContours < 0) {
                    std::printf(
                        "Glyph %4u  Component %2u  "
                        "References composite glyph %4u\n",
                        glyphIndex,
                        componentIndex,
                        component.glyphIndex);

                    ++nestedCount;
                    break;
                }
            }
        }

        if(nestedCount == 0) {
            std::printf("Not found.\n");
        }

        std::printf("\nUniformly Scaled Components\n");
        std::printf("---------------------------\n");

        for(u32 glyphIndex = 0;
            glyphIndex < result.font.glyf.compositeGlyphs.size() &&
            uniformScaleCount < kMaxResultsPerCase;
            ++glyphIndex) {
            const GlyphHeader& header =
                result.font.glyf.headers[glyphIndex];

            if(header.numContours >= 0) {
                continue;
            }

            const CompositeGlyph& glyph =
                result.font.glyf.compositeGlyphs[glyphIndex];

            for(u32 componentIndex = 0;
                componentIndex < glyph.components.size() &&
                uniformScaleCount < kMaxResultsPerCase;
                ++componentIndex) {
                const CompositeGlyphComponent& component =
                    glyph.components[componentIndex];

                if((component.flags & 0x0008) == 0) {
                    continue;
                }

                std::printf(
                    "Glyph %4u  Component %2u  "
                    "Source=%4u  Scale=%.4f  "
                    "Translate=(%.1f, %.1f)\n",
                    glyphIndex,
                    componentIndex,
                    component.glyphIndex,
                    component.transform.xx,
                    component.transform.dx,
                    component.transform.dy);

                ++uniformScaleCount;
            }
        }

        if(uniformScaleCount == 0) {
            std::printf("Not found.\n");
        }

        std::printf("\nIndependently Scaled Components\n");
        std::printf("-------------------------------\n");

        for(u32 glyphIndex = 0;
            glyphIndex < result.font.glyf.compositeGlyphs.size() &&
            xyScaleCount < kMaxResultsPerCase;
            ++glyphIndex) {
            const GlyphHeader& header =
                result.font.glyf.headers[glyphIndex];

            if(header.numContours >= 0) {
                continue;
            }

            const CompositeGlyph& glyph =
                result.font.glyf.compositeGlyphs[glyphIndex];

            for(u32 componentIndex = 0;
                componentIndex < glyph.components.size() &&
                xyScaleCount < kMaxResultsPerCase;
                ++componentIndex) {
                const CompositeGlyphComponent& component =
                    glyph.components[componentIndex];

                if((component.flags & 0x0040) == 0) {
                    continue;
                }

                std::printf(
                    "Glyph %4u  Component %2u  "
                    "Source=%4u  Scale=(%.4f, %.4f)  "
                    "Translate=(%.1f, %.1f)\n",
                    glyphIndex,
                    componentIndex,
                    component.glyphIndex,
                    component.transform.xx,
                    component.transform.yy,
                    component.transform.dx,
                    component.transform.dy);

                ++xyScaleCount;
            }
        }

        if(xyScaleCount == 0) {
            std::printf("Not found.\n");
        }

        std::printf("\nTwo-By-Two Transformed Components\n");
        std::printf("---------------------------------\n");

        for(u32 glyphIndex = 0;
            glyphIndex < result.font.glyf.compositeGlyphs.size() &&
            twoByTwoCount < kMaxResultsPerCase;
            ++glyphIndex) {
            const GlyphHeader& header =
                result.font.glyf.headers[glyphIndex];

            if(header.numContours >= 0) {
                continue;
            }

            const CompositeGlyph& glyph =
                result.font.glyf.compositeGlyphs[glyphIndex];

            for(u32 componentIndex = 0;
                componentIndex < glyph.components.size() &&
                twoByTwoCount < kMaxResultsPerCase;
                ++componentIndex) {
                const CompositeGlyphComponent& component =
                    glyph.components[componentIndex];

                if((component.flags & 0x0080) == 0) {
                    continue;
                }

                std::printf(
                    "Glyph %4u  Component %2u  Source=%4u  "
                    "Matrix=[%.4f %.4f; %.4f %.4f]  "
                    "Translate=(%.1f, %.1f)\n",
                    glyphIndex,
                    componentIndex,
                    component.glyphIndex,
                    component.transform.xx,
                    component.transform.xy,
                    component.transform.yx,
                    component.transform.yy,
                    component.transform.dx,
                    component.transform.dy);

                ++twoByTwoCount;
            }
        }

        if(twoByTwoCount == 0) {
            std::printf("Not found.\n");
        }
    }

    static void DumpCompositeGlyphTest(const ParseResult& result, u32 glyphIndex, const char* testName) {
        const CompositeGlyph* glyph = nullptr;

        if(!GlyfTable_GetCompositeGlyph(
            result.font.glyf,
            glyphIndex,
            &glyph)) {
            std::printf(
                "\n%s\n"
                "Glyph %u is not a parsed composite glyph.\n",
                testName,
                glyphIndex);

            return;
        }

        std::printf("\n%s\n", testName);
        std::printf("---------------------\n");
        std::printf("GlyphIndex:  %u\n", glyphIndex);

        std::printf(
            "Components:  %llu\n",
            static_cast<unsigned long long>(
                glyph->components.size()));

        for(u32 componentIndex = 0;
            componentIndex < glyph->components.size();
            ++componentIndex) {
            const CompositeGlyphComponent& component =
                glyph->components[componentIndex];

            bool componentIsComposite = false;

            if(component.glyphIndex <
                result.font.glyf.headers.size()) {
                componentIsComposite =
                    result.font.glyf.headers[
                        component.glyphIndex].numContours < 0;
            }

            std::printf(
                "[%u] Glyph=%u Type=%s "
                "Transform=[%.4f %.4f; %.4f %.4f] "
                "Translate=(%.1f, %.1f) "
                "Flags=0x%04X\n",
                componentIndex,
                component.glyphIndex,
                componentIsComposite
                ? "Composite"
                : "Simple",
                component.transform.xx,
                component.transform.xy,
                component.transform.yx,
                component.transform.yy,
                component.transform.dx,
                component.transform.dy,
                component.flags);
        }

        const GlyphOutline* resolvedOutline = nullptr;

        if(!GlyfTable_GetResolvedOutline(
            result.font.glyf,
            glyphIndex,
            &resolvedOutline)) {
            std::printf(
                "Failed to retrieve resolved outline "
                "for glyph %u.\n",
                glyphIndex);

            return;
        }

        u32 expectedContourCount = 0;
        u32 expectedSegmentCount = 0;

        for(u32 componentIndex = 0;
            componentIndex < glyph->components.size();
            ++componentIndex) {
            const CompositeGlyphComponent& component =
                glyph->components[componentIndex];

            const GlyphOutline* componentOutline = nullptr;

            if(!GlyfTable_GetResolvedOutline(
                result.font.glyf,
                component.glyphIndex,
                &componentOutline)) {
                std::printf(
                    "Failed to retrieve outline for "
                    "component glyph %u.\n",
                    component.glyphIndex);

                return;
            }

            expectedContourCount +=
                static_cast<u32>(
                    componentOutline->contours.size());

            expectedSegmentCount +=
                static_cast<u32>(
                    componentOutline->segments.size());
        }

        std::printf("\nResolved Outline\n");
        std::printf("----------------\n");
        std::printf(
            "ExpectedContours: %u\n",
            expectedContourCount);
        std::printf(
            "ResolvedContours: %llu\n",
            static_cast<unsigned long long>(
                resolvedOutline->contours.size()));
        std::printf(
            "ExpectedSegments: %u\n",
            expectedSegmentCount);
        std::printf(
            "ResolvedSegments: %llu\n",
            static_cast<unsigned long long>(
                resolvedOutline->segments.size()));

        std::printf("\nResolved Contours\n");
        std::printf("-----------------\n");

        for(u32 contourIndex = 0;
            contourIndex < resolvedOutline->contours.size();
            ++contourIndex) {
            const GlyphContour& contour =
                resolvedOutline->contours[contourIndex];

            std::printf(
                "Contour %u: FirstSegment=%u "
                "SegmentCount=%u\n",
                contourIndex,
                contour.firstSegment,
                contour.segmentCount);
        }
    }

    static void DumpUniformScaleVerification(const ParseResult& result, u32 compositeGlyphIndex, u32 componentIndex) {
        const CompositeGlyph* composite = nullptr;

        if(!GlyfTable_GetCompositeGlyph(
            result.font.glyf,
            compositeGlyphIndex,
            &composite)) {
            std::printf(
                "\nGlyph %u is not composite.\n",
                compositeGlyphIndex);

            return;
        }

        if(componentIndex >= composite->components.size()) {
            std::printf(
                "\nComposite glyph %u has no component %u.\n",
                compositeGlyphIndex,
                componentIndex);

            return;
        }

        const CompositeGlyphComponent& component =
            composite->components[componentIndex];

        const GlyphOutline* sourceOutline = nullptr;
        const GlyphOutline* resolvedOutline = nullptr;

        if(!GlyfTable_GetResolvedOutline(
            result.font.glyf,
            component.glyphIndex,
            &sourceOutline) ||
            !GlyfTable_GetResolvedOutline(
                result.font.glyf,
                compositeGlyphIndex,
                &resolvedOutline)) {
            std::printf(
                "\nFailed to retrieve outlines for "
                "uniform-scale verification.\n");

            return;
        }

        if(sourceOutline->segments.empty() ||
            resolvedOutline->segments.empty()) {
            std::printf(
                "\nUniform-scale verification has no segments.\n");

            return;
        }

        const GlyphSegment& source =
            sourceOutline->segments[0];

        // This assumes the tested component contributes the first
        // contour/segment of the resolved outline.
        const GlyphSegment& resolved =
            resolvedOutline->segments[0];

        const GlyphTransform& transform =
            component.transform;

        const GlyphOutlinePoint expectedStart = {
            transform.xx * source.start.x +
            transform.xy * source.start.y +
            transform.dx,

            transform.yx * source.start.x +
            transform.yy * source.start.y +
            transform.dy
        };

        const GlyphOutlinePoint expectedEnd = {
            transform.xx * source.end.x +
            transform.xy * source.end.y +
            transform.dx,

            transform.yx * source.end.x +
            transform.yy * source.end.y +
            transform.dy
        };

        std::printf("\nUniform Scale Verification\n");
        std::printf("--------------------------\n");
        std::printf(
            "CompositeGlyph: %u\n"
            "SourceGlyph:    %u\n"
            "Scale:          %.4f\n"
            "Translate:      (%.1f, %.1f)\n",
            compositeGlyphIndex,
            component.glyphIndex,
            transform.xx,
            transform.dx,
            transform.dy);

        std::printf(
            "Source Start:   (%.1f, %.1f)\n"
            "Expected Start: (%.1f, %.1f)\n"
            "Resolved Start: (%.1f, %.1f)\n",
            source.start.x,
            source.start.y,
            expectedStart.x,
            expectedStart.y,
            resolved.start.x,
            resolved.start.y);

        std::printf(
            "Source End:     (%.1f, %.1f)\n"
            "Expected End:   (%.1f, %.1f)\n"
            "Resolved End:   (%.1f, %.1f)\n",
            source.end.x,
            source.end.y,
            expectedEnd.x,
            expectedEnd.y,
            resolved.end.x,
            resolved.end.y);

        if(source.type == GlyphSegmentType::Quadratic) {
            const GlyphOutlinePoint expectedControl = {
                transform.xx * source.control.x +
                transform.xy * source.control.y +
                transform.dx,

                transform.yx * source.control.x +
                transform.yy * source.control.y +
                transform.dy
            };

            std::printf(
                "Source Control:   (%.1f, %.1f)\n"
                "Expected Control: (%.1f, %.1f)\n"
                "Resolved Control: (%.1f, %.1f)\n",
                source.control.x,
                source.control.y,
                expectedControl.x,
                expectedControl.y,
                resolved.control.x,
                resolved.control.y);
        }
    }

    static void DumpPointMatchedCompositeCandidates(const ParseResult& result) {
        static constexpr u32 kMaxResults = 10;

        u32 resultCount = 0;

        std::printf("\nPoint-Matched Composite Components\n");
        std::printf("----------------------------------\n");

        for(u32 glyphIndex = 0;
            glyphIndex < result.font.glyf.compositeGlyphs.size() &&
            resultCount < kMaxResults;
            ++glyphIndex) {
            if(glyphIndex >= result.font.glyf.headers.size()) {
                continue;
            }

            if(result.font.glyf.headers[glyphIndex].numContours >= 0) {
                continue;
            }

            const CompositeGlyph& glyph =
                result.font.glyf.compositeGlyphs[glyphIndex];

            for(u32 componentIndex = 0;
                componentIndex < glyph.components.size() &&
                resultCount < kMaxResults;
                ++componentIndex) {
                const CompositeGlyphComponent& component =
                    glyph.components[componentIndex];

                if(component.positioningMode !=
                    CompositePositioningMode::PointMatch) {
                    continue;
                }

                std::printf(
                    "Glyph %4u  Component %2u  "
                    "Source=%4u  "
                    "ParentPoint=%u  "
                    "ComponentPoint=%u  "
                    "Flags=0x%04X\n",
                    glyphIndex,
                    componentIndex,
                    component.glyphIndex,
                    component.parentPointIndex,
                    component.componentPointIndex,
                    component.flags);

                ++resultCount;
            }
        }

        if(resultCount == 0) {
            std::printf("Not found.\n");
        }
    }

    static void DumpVerticalMetrics(const ParseResult& result) {
        std::printf("\nVertical Metrics\n");
        std::printf("----------------\n");

        if(!result.font.hasVerticalMetrics) {
            std::printf("Not present.\n");
            return;
        }

        std::printf(
            "VHEA Version:       %u.%u\n",
            result.font.vhea.version >> 16,
            (result.font.vhea.version >> 12) & 0xFu);

        std::printf(
            "AdvanceHeightMax:   %u\n"
            "NumberOfVMetrics:   %u\n"
            "GlyphMetrics:       %llu\n"
            "FullMetrics:        %u\n"
            "CompressedMetrics:  %u\n",
            result.font.vhea.advanceHeightMax,
            result.font.vhea.numberOfVMetrics,
            static_cast<unsigned long long>(
                result.font.vmtx.metrics.size()),
            result.font.vmtx.fullMetricCount,
            result.font.vmtx.compressedMetricCount);

        const u32 dumpCount =
            result.font.vmtx.metrics.size() < 10
            ? static_cast<u32>(
                result.font.vmtx.metrics.size())
            : 10u;

        std::printf("\nFirst Vertical Metrics\n");
        std::printf("----------------------\n");

        for(u32 glyphIndex = 0;
            glyphIndex < dumpCount;
            ++glyphIndex) {
            const VerticalMetric& metric =
                result.font.vmtx.metrics[glyphIndex];

            std::printf(
                "Glyph %4u  Advance=%5u  TSB=%6d\n",
                glyphIndex,
                metric.advanceHeight,
                metric.topSideBearing);
        }
    }

    static void DumpParseResult(const FontFile& fontFile, const ParseResult& result) {
        const OffsetTable& offsetTable = result.offsetTable;
        const HeadTable& headTable = result.font.head;
        const MaxpTable& maxpTable = result.font.maxp;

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
        std::printf("Version:          %u\n", result.font.cmap.version);
        std::printf("EncodingRecords:  %llu\n", static_cast<unsigned long long>(result.font.cmap.encodingRecords.size()));
        std::printf("SelectedRecord:   %u\n", result.font.cmap.selectedRecordIndex);
        std::printf("SelectedFormat:   %u\n", result.font.cmap.selectedFormat);
        std::printf("Mappings:         %llu\n", static_cast<unsigned long long>(result.font.cmap.mappings.size()));

        for(u32 i = 0; i < result.font.cmap.encodingRecords.size(); ++i) {
            const CmapEncodingRecord& record = result.font.cmap.encodingRecords[i];

            std::printf("[%2u] Platform=%u Encoding=%u Offset=%u Format=%u\n",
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

            if(CmapTable_FindGlyph(result.font.cmap, codePoint, &glyphIndex)) {
                std::printf("U+%04X -> Glyph %u\n", codePoint, glyphIndex);
            }
            else {
                std::printf("U+%04X -> Missing\n", codePoint);
            }
        }

        std::printf("\nHHEA Table\n");
        std::printf("----------\n");
        std::printf("Version:             %.4f\n", Fixed16_16ToDouble(result.font.hhea.version));
        std::printf("Ascender:            %d\n", result.font.hhea.ascender);
        std::printf("Descender:           %d\n", result.font.hhea.descender);
        std::printf("LineGap:             %d\n", result.font.hhea.lineGap);
        std::printf("AdvanceWidthMax:     %u\n", result.font.hhea.advanceWidthMax);
        std::printf("MinLeftSideBearing:  %d\n", result.font.hhea.minLeftSideBearing);
        std::printf("MinRightSideBearing: %d\n", result.font.hhea.minRightSideBearing);
        std::printf("XMaxExtent:          %d\n", result.font.hhea.xMaxExtent);
        std::printf("CaretSlopeRise:      %d\n", result.font.hhea.caretSlopeRise);
        std::printf("CaretSlopeRun:       %d\n", result.font.hhea.caretSlopeRun);
        std::printf("CaretOffset:         %d\n", result.font.hhea.caretOffset);
        std::printf("NumberOfHMetrics:    %u\n", result.font.hhea.numberOfHMetrics);

        std::printf("\nHMTX Table\n");
        std::printf("----------\n");

        const u32 glyphCount = result.font.maxp.numGlyphs;
        const u32 horizontalMetricCount = result.font.hhea.numberOfHMetrics;
        const u32 compressedMetricCount = glyphCount - horizontalMetricCount;

        std::printf("GlyphMetrics:       %llu\n", static_cast<unsigned long long>(result.font.hmtx.metrics.size()));
        std::printf("FullMetrics:        %u\n", horizontalMetricCount);
        std::printf("CompressedMetrics:  %u\n", compressedMetricCount);

        std::printf("\nFirst Horizontal Metrics\n");
        std::printf("------------------------\n");

        const u32 firstMetricCount = glyphCount < 10 ? glyphCount : 10u;

        for(u32 glyphIndex = 0; glyphIndex < firstMetricCount; ++glyphIndex) {
            const HorizontalMetric& metric = result.font.hmtx.metrics[glyphIndex];
            std::printf("Glyph %4u  Advance=%5u  LSB=%6d\n", glyphIndex, metric.advanceWidth, metric.leftSideBearing);
        }

        if(compressedMetricCount > 0) {
            std::printf("\nHMTX Compression Boundary\n");
            std::printf("-------------------------\n");

            const u32 firstCompressedGlyph = horizontalMetricCount;
            const u32 firstGlyphToPrint = firstCompressedGlyph > 2 ? firstCompressedGlyph - 2 : 0;
            const u32 lastGlyphToPrint = firstCompressedGlyph + 3 < glyphCount ? firstCompressedGlyph + 3 : glyphCount;

            for(u32 glyphIndex = firstGlyphToPrint; glyphIndex < lastGlyphToPrint; ++glyphIndex) {
                const HorizontalMetric& metric = result.font.hmtx.metrics[glyphIndex];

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

            if(!GlyfTable_GetGlyphHeader(result.font.glyf, glyphIndex, &header)) {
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

        u32 glyphIndex = 599;

        //DumpCompositeGlyphTest(result, glyphIndex, "Nested Composite Test");
        //DumpSimpleGlyphEdgeCases(result);
        DumpCompositeGlyphEdgeCases(result);
        //DumpUniformScaleVerification(result, 3524, 0);
        //DumpPointMatchedCompositeCandidates(result);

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