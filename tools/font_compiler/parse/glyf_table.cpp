#include "glyf_table.h"
#include "loca_table.h"

#include "font_endian.h"
#include <climits>

namespace Font {

    static constexpr u32 kGlyphHeaderSize = 10;
	
    static constexpr u8 kOnCurvePoint = 0x01;
    static constexpr u8 kXShortVector = 0x02;
    static constexpr u8 kYShortVector = 0x04;
    static constexpr u8 kRepeatFlag = 0x08;
    static constexpr u8 kXIsSameOrPositive = 0x10;
    static constexpr u8 kYIsSameOrPositive = 0x20;

    static constexpr u16 kArg1And2AreWords = 0x0001;
    static constexpr u16 kArgsAreXYValues = 0x0002;
    static constexpr u16 kRoundXYToGrid = 0x0004;
    static constexpr u16 kWeHaveAScale = 0x0008;
    static constexpr u16 kMoreComponents = 0x0020;
    static constexpr u16 kWeHaveXYScale = 0x0040;
    static constexpr u16 kWeHaveTwoByTwo = 0x0080;
    static constexpr u16 kWeHaveInstructions = 0x0100;
    static constexpr u16 kUseMyMetrics = 0x0200;
    static constexpr u16 kOverlapCompound = 0x0400;
    static constexpr u16 kScaledComponentOffset = 0x0800;
    static constexpr u16 kUnscaledComponentOffset = 0x1000;

    static bool GlyphHeader_ParseGlyphHeader(const u8* glyphData, u32 glyphLength, GlyphHeader* outHeader) {

        if(glyphData == nullptr || outHeader == nullptr) {
            return false;
        }

        if(glyphLength < kGlyphHeaderSize) {
            return false;
        }

        GlyphHeader header = {};

        header.numContours = ReadSignedBigEndian16(glyphData + 0);
        header.xMin = ReadSignedBigEndian16(glyphData + 2);
        header.yMin = ReadSignedBigEndian16(glyphData + 4);
        header.xMax = ReadSignedBigEndian16(glyphData + 6);
        header.yMax = ReadSignedBigEndian16(glyphData + 8);

        *outHeader = header;
        return true;
    }

    static GlyphOutlinePoint GlyphOutlinePoint_FromGlyphPoint(const GlyphPoint& point) {
        GlyphOutlinePoint result = {};

        result.x = static_cast<f32>(point.x);
        result.y = static_cast<f32>(point.y);

        return result;
    }

    static GlyphOutlinePoint GlyphOutlinePoint_Midpoint(const GlyphOutlinePoint& a, const GlyphOutlinePoint& b) {
        GlyphOutlinePoint result = {};

        result.x = (a.x + b.x) * 0.5f;
        result.y = (a.y + b.y) * 0.5f;

        return result;
    }

    static bool GlyphOutlinePoint_Equals(const GlyphOutlinePoint& a, const GlyphOutlinePoint& b) {
        return a.x == b.x && a.y == b.y;
    }

    static void SimpleGlyph_AddLineSegment(SimpleGlyph* glyph, const GlyphOutlinePoint& start, const GlyphOutlinePoint& end) {
        GlyphSegment segment = {};

        segment.type = GlyphSegmentType::Line;
        segment.start = start;
        segment.end = end;

        glyph->segments.push_back(segment);
    }

    static void SimpleGlyph_AddQuadraticSegment(SimpleGlyph* glyph, const GlyphOutlinePoint& start, const GlyphOutlinePoint& control, const GlyphOutlinePoint& end) {
        GlyphSegment segment = {};

        segment.type = GlyphSegmentType::Quadratic;
        segment.start = start;
        segment.control = control;
        segment.end = end;

        glyph->segments.push_back(segment);
    }

    static bool SimpleGlyph_BuildContourSegments(SimpleGlyph* glyph, u32 contourStart, u32 contourEnd) {
        if(glyph == nullptr) {
            return false;
        }

        if(contourStart > contourEnd || contourEnd >= glyph->points.size()) {
            return false;
        }

        const u32 contourPointCount = contourEnd - contourStart + 1u;

        if(contourPointCount == 0) {
            return false;
        }

        const GlyphPoint& firstRawPoint = glyph->points[contourStart];
        const GlyphPoint& lastRawPoint = glyph->points[contourEnd];
        const GlyphOutlinePoint firstPoint = GlyphOutlinePoint_FromGlyphPoint(firstRawPoint);
        const GlyphOutlinePoint lastPoint = GlyphOutlinePoint_FromGlyphPoint(lastRawPoint);

        GlyphOutlinePoint contourStartPoint = {};

        u32 cursor = contourStart;
        u32 remainingPointCount = contourPointCount;

        if(firstRawPoint.onCurve) {
            // The first stored point is the contour start.
            contourStartPoint = firstPoint;

            cursor = contourStart + 1u;
            remainingPointCount -= 1u;
        }
        else if(lastRawPoint.onCurve) {
            // The contour begins at the final stored on-curve point.
            contourStartPoint = lastPoint;

            cursor = contourStart;
            remainingPointCount -= 1u;
        }
        else {
            // Both endpoints are off-curve. TrueType implies an
            // on-curve midpoint between them.
            contourStartPoint = GlyphOutlinePoint_Midpoint(lastPoint, firstPoint);
            cursor = contourStart;
        }

        GlyphOutlinePoint currentPoint = contourStartPoint;

        while(remainingPointCount > 0) {
            if(cursor > contourEnd) {
                cursor = contourStart;
            }

            const GlyphPoint& rawPoint = glyph->points[cursor];
            const GlyphOutlinePoint point = GlyphOutlinePoint_FromGlyphPoint(rawPoint);

            if(rawPoint.onCurve) {
                SimpleGlyph_AddLineSegment(glyph, currentPoint, point);

                currentPoint = point;
                ++cursor;
                --remainingPointCount;

                continue;
            }

            // The current raw point is an off-curve control point.
            u32 nextIndex = cursor + 1u;

            if(nextIndex > contourEnd) {
                nextIndex = contourStart;
            }

            const GlyphPoint& nextRawPoint = glyph->points[nextIndex];

            const GlyphOutlinePoint nextPoint = GlyphOutlinePoint_FromGlyphPoint(nextRawPoint);

            if(nextRawPoint.onCurve) {
                SimpleGlyph_AddQuadraticSegment(glyph, currentPoint, point, nextPoint);

                currentPoint = nextPoint;
                cursor = nextIndex + 1u;

                // Consume the control point and the following
                // on-curve endpoint when both remain unprocessed.
                if(remainingPointCount >= 2u) {
                    remainingPointCount -= 2u;
                }
                else {
                    remainingPointCount = 0;
                }
            }
            else {
                const GlyphOutlinePoint impliedPoint = GlyphOutlinePoint_Midpoint(point, nextPoint);
                SimpleGlyph_AddQuadraticSegment(glyph, currentPoint, point, impliedPoint);

                currentPoint = impliedPoint;

                // Consume only the current control point. The next
                // off-curve point becomes the next segment's control.
                ++cursor;
                --remainingPointCount;
            }
        }

        // Close contours that did not already terminate at their
        // starting point.
        if(!GlyphOutlinePoint_Equals(currentPoint, contourStartPoint)) {
            SimpleGlyph_AddLineSegment(glyph, currentPoint, contourStartPoint);
        }

        return true;
    }

    static bool SimpleGlyph_BuildSegments(SimpleGlyph* glyph) {
        if(glyph == nullptr) {
            return false;
        }

        glyph->segments.clear();
        glyph->contours.clear();

        u32 contourStart = 0;

        for(u32 contourIndex = 0; contourIndex < glyph->contourEndPoints.size(); ++contourIndex) {
            const u32 contourEnd = glyph->contourEndPoints[contourIndex];

            GlyphContour contour = {};

            contour.firstSegment = static_cast<u32>(glyph->segments.size());

            if(!SimpleGlyph_BuildContourSegments(glyph, contourStart, contourEnd)) {
                std::printf("Font glyf error: failed to build segments for contour %u.\n", contourIndex);
                return false;
            }

            contour.segmentCount = static_cast<u32>(glyph->segments.size()) - contour.firstSegment;
            glyph->contours.push_back(contour);

            contourStart = contourEnd + 1u;
        }

        return true;
    }

    static bool SimpleGlyph_Parse(const u8* glyphData, u32 glyphLength, const GlyphHeader& header, SimpleGlyph* outGlyph) {
        if(glyphData == nullptr || outGlyph == nullptr) {
            return false;
        }

        if(header.numContours <= 0) {
            return false;
        }

        const u32 contourCount = static_cast<u32>(header.numContours);
        u64 cursor = kGlyphHeaderSize;
        const u64 contourEndPointsSize = static_cast<u64>(contourCount) * 2ull;

        if(cursor > glyphLength || contourEndPointsSize > glyphLength - cursor) {
            std::printf("Font glyf error: simple glyph contour endpoints extend beyond glyph data.\n");
            return false;
        }

        SimpleGlyph glyph = {};
        glyph.contourEndPoints.resize(contourCount);

        u16 previousEndPoint = 0;

        for(u32 contourIndex = 0; contourIndex < contourCount; ++contourIndex) {
            const u16 endPoint = ReadBigEndian16(glyphData + cursor);

            if(contourIndex > 0 && endPoint <= previousEndPoint) {
                std::printf("Font glyf error: simple glyph contour endpoints are not strictly increasing.\n");
                return false;
            }

            glyph.contourEndPoints[contourIndex] = endPoint;
            previousEndPoint = endPoint;
            cursor += 2;
        }

        const u32 pointCount = static_cast<u32>(glyph.contourEndPoints[contourCount - 1]) + 1u;

        if(cursor > glyphLength || 2ull > glyphLength - cursor) {
            std::printf("Font glyf error: simple glyph is missing instruction length.\n");
            return false;
        }

        const u16 instructionLength = ReadBigEndian16(glyphData + cursor);
        cursor += 2;

        if(cursor > glyphLength || instructionLength > glyphLength - cursor) {
            std::printf("Font glyf error: simple glyph instructions extend beyond glyph data.\n");
            return false;
        }

        // We do not execute TrueType hinting instructions.
        cursor += instructionLength;

        Container::Array<u8> flags = {};
        flags.resize(pointCount);

        u32 decodedFlagCount = 0;

        while(decodedFlagCount < pointCount) {
            if(cursor >= glyphLength) {
                std::printf("Font glyf error: simple glyph flags extend beyond glyph data.\n");
                return false;
            }

            const u8 flag = glyphData[cursor++];

            flags[decodedFlagCount++] = flag;

            if((flag & kRepeatFlag) != 0) {
                if(cursor >= glyphLength) {
                    std::printf("Font glyf error: repeated glyph flag is missing its repeat count.\n");
                    return false;
                }

                const u8 repeatCount = glyphData[cursor++];

                if(static_cast<u32>(repeatCount) > pointCount - decodedFlagCount) {
                    std::printf("Font glyf error: repeated glyph flags exceed point count.\n");
                    return false;
                }

                for(u32 repeatIndex = 0; repeatIndex < repeatCount; ++repeatIndex) {
                    flags[decodedFlagCount++] = flag;
                }
            }
        }

        glyph.points.resize(pointCount);

        i32 currentX = 0;

        for(u32 pointIndex = 0; pointIndex < pointCount; ++pointIndex) {
            const u8 flag = flags[pointIndex];

            i32 deltaX = 0;

            if((flag & kXShortVector) != 0) {
                if(cursor >= glyphLength) {
                    std::printf("Font glyf error: x-coordinate data extends beyond glyph data.\n");
                    return false;
                }

                const u8 magnitude = glyphData[cursor++];

                deltaX = (flag & kXIsSameOrPositive) != 0 ? static_cast<i32>(magnitude) : -static_cast<i32>(magnitude);
            }
            else if((flag & kXIsSameOrPositive) == 0) {
                if(cursor > glyphLength || 2ull > glyphLength - cursor) {
                    std::printf("Font glyf error: x-coordinate data extends beyond glyph data.\n");

                    return false;
                }

                deltaX = ReadSignedBigEndian16(glyphData + cursor);
                cursor += 2;
            }

            currentX += deltaX;

            if(currentX < INT16_MIN || currentX > INT16_MAX) {
                std::printf("Font glyf error : reconstructed x coordinate exceeds i16 range.\n");
                return false;
            }

            glyph.points[pointIndex].x = static_cast<i16>(currentX);
        }

        i32 currentY = 0;

        for(u32 pointIndex = 0; pointIndex < pointCount; ++pointIndex) {
            const u8 flag = flags[pointIndex];

            i32 deltaY = 0;

            if((flag & kYShortVector) != 0) {
                if(cursor >= glyphLength) {
                    std::printf("Font glyf error: y-coordinate data extends beyond glyph data.\n");
                    return false;
                }

                const u8 magnitude = glyphData[cursor++];

                deltaY = (flag & kYIsSameOrPositive) != 0 ? static_cast<i32>(magnitude) : -static_cast<i32>(magnitude);
            }
            else if((flag & kYIsSameOrPositive) == 0) {
                if(cursor > glyphLength || 2ull > glyphLength - cursor) {
                    std::printf("Font glyf error: y-coordinate data extends beyond glyph data.\n");
                    return false;
                }

                deltaY = ReadSignedBigEndian16(glyphData + cursor);
                cursor += 2;
            }

            currentY += deltaY;

            if(currentY < INT16_MIN || currentY > INT16_MAX) {
                std::printf("Font glyf error: reconstructed y coordinate exceeds i16 range.\n");
                return false;
            }

            glyph.points[pointIndex].y = static_cast<i16>(currentY);
            glyph.points[pointIndex].onCurve = (flag & kOnCurvePoint) != 0;
        }

        if(!SimpleGlyph_BuildSegments(&glyph)) {
            return false;
        }

        *outGlyph = std::move(glyph);
        return true;
    }

    static bool CompositeGlyph_Parse(const u8* glyphData, u32 glyphLength, u16 glyphCount, CompositeGlyph* outGlyph) {
        if(glyphData == nullptr || outGlyph == nullptr) {
            return false;
        }

        CompositeGlyph glyph = {};

        u64 cursor = kGlyphHeaderSize;
        u16 flags = 0;

        do {
            if(cursor > glyphLength || 4ull > glyphLength - cursor) {
                std::printf("Font glyf error: composite component header extends beyond glyph data.\n");
                return false;
            }

            flags = ReadBigEndian16(glyphData + cursor);
            const u16 componentGlyphIndex = ReadBigEndian16(glyphData + cursor + 2);
            cursor += 4;

            if(componentGlyphIndex >= glyphCount) {
                std::printf("Font glyf error: composite component references invalid glyph %u.\n", componentGlyphIndex);
                return false;
            }

            CompositeGlyphComponent component = {};

            component.glyphIndex = componentGlyphIndex;
            component.flags = flags;

            i32 argument1 = 0;
            i32 argument2 = 0;

            if((flags & kArg1And2AreWords) != 0) {
                if(cursor > glyphLength || 4ull > glyphLength - cursor) {
                    std::printf("Font glyf error: composite component arguments extend beyond glyph data.\n");
                    return false;
                }

                argument1 = ReadSignedBigEndian16(glyphData + cursor);
                argument2 = ReadSignedBigEndian16(glyphData + cursor + 2);
                cursor += 4;
            }
            else {
                if(cursor > glyphLength || 2ull > glyphLength - cursor) {
                    std::printf("Font glyf error: composite component arguments extend beyond glyph data.\n");
                    return false;
                }

                argument1 = static_cast<i8>(glyphData[cursor]);
                argument2 = static_cast<i8>(glyphData[cursor + 1]);
                cursor += 2;
            }

            if((flags & kArgsAreXYValues) != 0) {
                component.transform.dx = static_cast<f32>(argument1);
                component.transform.dy = static_cast<f32>(argument2);
            }
            else {
                std::printf("Font glyf error: point-matched composite components are not supported yet.\n");
                return false;
            }

            if((flags & kWeHaveAScale) != 0) {
                if(cursor > glyphLength || 2ull > glyphLength - cursor) {
                    std::printf("Font glyf error: composite scale extends beyond glyph data.\n");
                    return false;
                }

                const f32 scale = ReadF2Dot14(glyphData + cursor);
                cursor += 2;

                component.transform.xx = scale;
                component.transform.yy = scale;
            }
            else if((flags & kWeHaveXYScale) != 0) {
                if(cursor > glyphLength || 4ull > glyphLength - cursor) {
                    std::printf("Font glyf error: composite XY scale extends beyond glyph data.\n");
                    return false;
                }

                component.transform.xx = ReadF2Dot14(glyphData + cursor);
                component.transform.yy = ReadF2Dot14(glyphData + cursor + 2);

                cursor += 4;
            }
            else if((flags & kWeHaveTwoByTwo) != 0) {
                if(cursor > glyphLength || 8ull > glyphLength - cursor) {
                    std::printf("Font glyf error: composite transform extends beyond glyph data.\n");
                    return false;
                }

                component.transform.xx = ReadF2Dot14(glyphData + cursor + 0);
                component.transform.xy = ReadF2Dot14(glyphData + cursor + 2);
                component.transform.yx = ReadF2Dot14(glyphData + cursor + 4);
                component.transform.yy = ReadF2Dot14(glyphData + cursor + 6);

                cursor += 8;
            }

            glyph.components.push_back(component);

        }
        while((flags & kMoreComponents) != 0);

        if((flags & kWeHaveInstructions) != 0) {
            if(cursor > glyphLength || 2ull > glyphLength - cursor) {
                std::printf("Font glyf error: composite glyph is missing instruction length.\n");
                return false;
            }

            const u16 instructionLength = ReadBigEndian16(glyphData + cursor);
            cursor += 2;

            if(cursor > glyphLength || instructionLength > glyphLength - cursor) {
                std::printf("Font glyf error: composite instructions extend beyond glyph data.\n");
                return false;
            }

            cursor += instructionLength;
        }

        *outGlyph = std::move(glyph);

        return true;
    }

    bool GlyfTable_Parse(const FontFile& file, ParseResult* result) {

        if(result == nullptr) {
            std::printf("Font glyf error: parse result is null.\n");
            return false;
        }

        result->glyf = {};

        if(file.data == nullptr) {
            std::printf("Font glyf error: font file has no data.\n");
            return false;
        }

        const TableRecord* glyfRecord = FindTable(*result, kTagGlyf);

        if(glyfRecord == nullptr) {
            std::printf("Font glyf error: required 'glyf' table is missing.\n");
            return false;
        }

        const u64 tableOffset = glyfRecord->offset;
        const u64 tableLength = glyfRecord->length;

        if(tableOffset > file.size || tableLength > file.size - tableOffset) {
            std::printf("Font glyf error: table lies outside file bounds.\n");
            return false;
        }

        const u8* tableData = file.data + tableOffset;
        const u32 glyphCount = result->maxp.numGlyphs;

        GlyfTable table = {};

        table.headers.resize(glyphCount);
        table.hasData.resize(glyphCount);
        table.simpleGlyphs.resize(glyphCount);
        table.compositeGlyphs.resize(glyphCount);

        for(u32 glyphIndex = 0; glyphIndex < glyphCount; ++glyphIndex) {
            u32 glyphOffset = 0;
            u32 glyphLength = 0;

            if(!LocaTable_GetGlyphRange(result->loca, glyphIndex, &glyphOffset, &glyphLength)) {
                std::printf("Font glyf error: failed to retrieve glyph range for glyph %u.\n", glyphIndex);
                return false;
            }

            if(glyphLength == 0) {
                table.hasData[glyphIndex] = 0;
                continue;
            }

            if(glyphOffset > tableLength || glyphLength > tableLength - glyphOffset) {
                std::printf("Font glyf error: glyph %u extends beyond the 'glyf' table.\n", glyphIndex);
                return false;
            }

            if(glyphLength < 10) {
                std::printf("Font glyf error: glyph %u is too small to contain a glyph header.\n", glyphIndex);
                return false;
            }

            const u8* glyphData = tableData + glyphOffset;

            GlyphHeader header = {};

            if(!GlyphHeader_ParseGlyphHeader(glyphData, glyphLength, &header)) {
                std::printf("Font glyf error: failed to parse header for glyph %u.\n", glyphIndex);
                return false;
            }

            table.headers[glyphIndex] = header;
            table.hasData[glyphIndex] = 1;

            if(header.numContours > 0) {
                if(!SimpleGlyph_Parse(glyphData, glyphLength, header, &table.simpleGlyphs[glyphIndex])) {
                    std::printf("Font glyf error: failed to parse simple glyph %u.\n", glyphIndex);
                    return false;
                }
            }
            else if(header.numContours < 0) {
                if(!CompositeGlyph_Parse(glyphData, glyphLength, static_cast<u16>(glyphCount), &table.compositeGlyphs[glyphIndex])) {
                    std::printf("Font glyf error: failed to parse composite glyph %u.\n", glyphIndex);
                    return false;
                }
            }
        }

        result->glyf = std::move(table);

        return true;
    }

    bool GlyfTable_GetGlyphHeader(const GlyfTable& table, u32 glyphIndex, const GlyphHeader** outHeader) {
        if(outHeader == nullptr) {
            return false;
        }

        *outHeader = nullptr;

        if(glyphIndex >= table.headers.size() || glyphIndex >= table.hasData.size())
        {
            return false;
        }

        if(table.hasData[glyphIndex] == 0) {
            return false;
        }

        *outHeader = &table.headers[glyphIndex];
        return true;
    }

    bool GlyfTable_GetSimpleGlyph(const GlyfTable& table, u32 glyphIndex, const SimpleGlyph** outGlyph) {
        if(outGlyph == nullptr) {
            return false;
        }

        *outGlyph = nullptr;

        if(glyphIndex >= table.headers.size() || glyphIndex >= table.simpleGlyphs.size()) {
            return false;
        }

        if(table.headers[glyphIndex].numContours <= 0) {
            return false;
        }

        *outGlyph = &table.simpleGlyphs[glyphIndex];

        return true;
    }

    bool GlyfTable_GetCompositeGlyph(const GlyfTable& table, u32 glyphIndex, const CompositeGlyph** outGlyph) {
        if(outGlyph == nullptr) {
            return false;
        }

        *outGlyph = nullptr;

        if(glyphIndex >= table.headers.size() || glyphIndex >= table.compositeGlyphs.size()) {
            return false;
        }

        if(table.headers[glyphIndex].numContours >= 0) {
            return false;
        }

        *outGlyph = &table.compositeGlyphs[glyphIndex];
        return true;
    }
}