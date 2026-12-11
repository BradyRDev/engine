// ------------------------------------------------------------
// TrueType 'glyf' parser
//
// Supported:
//
// • Simple glyphs
// • Composite glyphs
// • Nested composites
// • Point matching
// • Phantom points
// • Horizontal metrics
// • Vertical metrics
// • Full affine transforms
//
// This parser intentionally validates malformed fonts and
// preserves complete outline topology for offline processing.
// ------------------------------------------------------------
#include "glyf_table.h"

#include <font_endian.h>
#include <cstdio>
#include <utility>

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

    static constexpr u32 kMaxCompositeResolveDepth = 64;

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

        glyph->outline.segments.push_back(segment);
    }

    static void SimpleGlyph_AddQuadraticSegment(SimpleGlyph* glyph, const GlyphOutlinePoint& start, const GlyphOutlinePoint& control, const GlyphOutlinePoint& end) {
        GlyphSegment segment = {};

        segment.type = GlyphSegmentType::Quadratic;
        segment.start = start;
        segment.control = control;
        segment.end = end;

        glyph->outline.segments.push_back(segment);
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

        glyph->outline.points.resize(glyph->points.size());

        for(u32 pointIndex = 0; pointIndex < glyph->points.size(); ++pointIndex) {
            glyph->outline.points[pointIndex] = {
                static_cast<f32>(glyph->points[pointIndex].x),
                static_cast<f32>(glyph->points[pointIndex].y)
            };
        }

        glyph->outline.segments.clear();
        glyph->outline.contours.clear();

        u32 contourStart = 0;

        for(u32 contourIndex = 0; contourIndex < glyph->contourEndPoints.size(); ++contourIndex) {
            const u32 contourEnd = glyph->contourEndPoints[contourIndex];

            GlyphContour contour = {};

            contour.firstSegment = static_cast<u32>(glyph->outline.segments.size());

            if(!SimpleGlyph_BuildContourSegments(glyph, contourStart, contourEnd)) {
                std::printf("Font glyf error: failed to build segments for contour %u.\n", contourIndex);
                return false;
            }

            contour.segmentCount = static_cast<u32>(glyph->outline.segments.size()) - contour.firstSegment;
            glyph->outline.contours.push_back(contour);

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

            u16 rawArgument1 = 0;
            u16 rawArgument2 = 0;

            if((flags & kArg1And2AreWords) != 0) {
                if(cursor > glyphLength || 4ull > glyphLength - cursor) {
                    std::printf("Font glyf error: composite component arguments extend beyond glyph data.\n");
                    return false;
                }

                rawArgument1 = ReadBigEndian16(glyphData + cursor);
                rawArgument2 = ReadBigEndian16(glyphData + cursor + 2);
                cursor += 4;
            }
            else {
                if(cursor > glyphLength || 2ull > glyphLength - cursor) {
                    std::printf("Font glyf error: composite component arguments extend beyond glyph data.\n");
                    return false;
                }

                rawArgument1 = glyphData[cursor];
                rawArgument2 = glyphData[cursor + 1];
                cursor += 2;
            }

            if((flags & kArgsAreXYValues) != 0) {
                component.positioningMode = CompositePositioningMode::XYOffset;

                if((flags & kArg1And2AreWords) != 0) {
                    component.transform.dx = static_cast<f32>(static_cast<i16>(rawArgument1));
                    component.transform.dy = static_cast<f32>(static_cast<i16>(rawArgument2));
                }
                else {
                    component.transform.dx = static_cast<f32>(static_cast<i8>(rawArgument1));
                    component.transform.dy = static_cast<f32>(static_cast<i8>(rawArgument2));
                }
            }
            else {
                component.positioningMode = CompositePositioningMode::PointMatch;

                component.parentPointIndex = rawArgument1;
                component.componentPointIndex = rawArgument2;
            }

            const u32 transformFlagCount =
                ((flags & kWeHaveAScale) != 0 ? 1u : 0u) +
                ((flags & kWeHaveXYScale) != 0 ? 1u : 0u) +
                ((flags & kWeHaveTwoByTwo) != 0 ? 1u : 0u);

            if(transformFlagCount > 1u) {
                std::printf("Font glyf error: composite component has multiple transform formats.\n");
                return false;
            }

            if((flags & kWeHaveAScale) != 0) {
                if(cursor > glyphLength || 2ull > glyphLength - cursor) {
                    std::printf("Font glyf error: composite scale extends beyond glyph data.\n");
                    return false;
                }

                const i16 rawScale = ReadSignedBigEndian16(glyphData + cursor);
                const f32 scale = static_cast<f32>(rawScale) / 16384.0f;

                component.transform.xx = scale;
                component.transform.yy = scale;

                cursor += 2;
            }
            else if((flags & kWeHaveXYScale) != 0) {
                if(cursor > glyphLength || 4ull > glyphLength - cursor) {
                    std::printf("Font glyf error: composite XY scale extends beyond glyph data.\n");
                    return false;
                }

                const i16 rawScaleX = ReadSignedBigEndian16(glyphData + cursor);
                const i16 rawScaleY = ReadSignedBigEndian16(glyphData + cursor + 2);

                component.transform.xx = static_cast<f32>(rawScaleX) / 16384.0f;
                component.transform.yy = static_cast<f32>(rawScaleY) / 16384.0f;

                cursor += 4;
            }
            else if((flags & kWeHaveTwoByTwo) != 0) {
                if(cursor > glyphLength || 8ull > glyphLength - cursor) {
                    std::printf("Font glyf error: composite 2x2 transform extends beyond glyph data.\n");
                    return false;
                }

                component.transform.xx = static_cast<f32>(ReadSignedBigEndian16(glyphData + cursor + 0)) / 16384.0f;
                component.transform.yx = static_cast<f32>(ReadSignedBigEndian16(glyphData + cursor + 2)) / 16384.0f;
                component.transform.xy = static_cast<f32>(ReadSignedBigEndian16(glyphData + cursor + 4)) / 16384.0f;
                component.transform.yy = static_cast<f32>(ReadSignedBigEndian16(glyphData + cursor + 6)) / 16384.0f;

                cursor += 8;
            }

            if(glyph.components.size() == 0 && component.positioningMode == CompositePositioningMode::PointMatch) {
                std::printf("Font glyf error: the first component must use XY positioning.\n");
                return false;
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

    static GlyphOutlinePoint GlyphTransform_ApplyPoint(const GlyphTransform& transform, const GlyphOutlinePoint& point) {
        GlyphOutlinePoint result = {};

        result.x = (transform.xx * point.x) + (transform.xy * point.y) + transform.dx;
        result.y = (transform.yx * point.x) + (transform.yy * point.y) + transform.dy;

        return result;
    }

    static GlyphSegment GlyphTransform_ApplySegment(const GlyphTransform& transform, const GlyphSegment& segment) {
        GlyphSegment result = segment;

        result.start = GlyphTransform_ApplyPoint(transform, segment.start);
        result.end = GlyphTransform_ApplyPoint(transform, segment.end);

        if(segment.type == GlyphSegmentType::Quadratic) {
            result.control = GlyphTransform_ApplyPoint(transform, segment.control);
        }

        return result;
    }

    static bool GlyphOutline_AppendTransformed(GlyphOutline* destination, const GlyphOutline& source, const GlyphTransform& transform) {
        if(destination == nullptr) {
            return false;
        }

        for(u32 pointIndex = 0; pointIndex < source.points.size(); ++pointIndex) {
            destination->points.push_back(GlyphTransform_ApplyPoint(transform, source.points[pointIndex]));
        }

        for(u32 contourIndex = 0; contourIndex < source.contours.size(); ++contourIndex) {
            const GlyphContour& sourceContour = source.contours[contourIndex];

            GlyphContour destinationContour = {};

            destinationContour.firstSegment = static_cast<u32>(destination->segments.size());

            destinationContour.segmentCount = sourceContour.segmentCount;

            for(u32 localSegmentIndex = 0; localSegmentIndex < sourceContour.segmentCount; ++localSegmentIndex) {
                const u32 sourceSegmentIndex = sourceContour.firstSegment + localSegmentIndex;
                destination->segments.push_back(GlyphTransform_ApplySegment(transform, source.segments[sourceSegmentIndex]));
            }

            destination->contours.push_back(destinationContour);
        }

        return true;
    }

    static const GlyphOutline* GlyfTable_GetResolvedOutlineInternal(const GlyfTable& table, u32 glyphIndex) {
        const GlyphHeader& header = table.headers[glyphIndex];

        if(header.numContours >= 0) {
            return &table.simpleGlyphs[glyphIndex].outline;
        }
        return &table.compositeGlyphs[glyphIndex].resolvedOutline;
    }

    static bool GlyphPhantomPoints_Build(const GlyphHeader& header, const HorizontalMetric& horizontalMetric, const VerticalMetric* verticalMetric, GlyphPhantomPoints* outPoints) {
        if(outPoints == nullptr) {
            return false;
        }

        GlyphPhantomPoints points = {};

        const f32 leftX = static_cast<f32>(header.xMin) - static_cast<f32>(horizontalMetric.leftSideBearing);

        points.leftSideBearing = { leftX, 0.0f };
        points.advanceWidth = { leftX + static_cast<f32>(horizontalMetric.advanceWidth), 0.0f };
        points.hasHorizontal = true;

        if(verticalMetric != nullptr) {
            const f32 verticalOriginY = static_cast<f32>(header.yMax) + static_cast<f32>(verticalMetric->topSideBearing);

            points.topOrigin = { 0.0f, verticalOriginY };
            points.advanceHeight = { 0.0f, verticalOriginY - static_cast<f32>(verticalMetric->advanceHeight) };
            points.hasVertical = true;
        }

        *outPoints = points;
        return true;
    }

    static const GlyphPhantomPoints* GlyfTable_GetPhantomPointsInternal(const GlyfTable& table, u32 glyphIndex) {
        if(glyphIndex >= table.headers.size()) {
            return nullptr;
        }

        if(table.headers[glyphIndex].numContours >= 0) {
            return &table.simpleGlyphs[glyphIndex].phantomPoints;
        }

        return &table.compositeGlyphs[glyphIndex].phantomPoints;
    }

    static bool GlyphPhantomPoints_ResolveIndex(const GlyphPhantomPoints& phantomPoints, u32 phantomIndex, GlyphOutlinePoint* outPoint) {
        if(outPoint == nullptr) {
            return false;
        }

        switch(phantomIndex) {
            case 0:
            {
                if(!phantomPoints.hasHorizontal) {
                    return false;
                }

                *outPoint = phantomPoints.leftSideBearing;
                return true;
            }

            case 1:
            {
                if(!phantomPoints.hasHorizontal) {
                    return false;
                }

                *outPoint = phantomPoints.advanceWidth;
                return true;
            }

            case 2:
            {
                if(!phantomPoints.hasVertical) {
                    return false;
                }

                *outPoint = phantomPoints.topOrigin;
                return true;
            }

            case 3:
            {
                if(!phantomPoints.hasVertical) {
                    return false;
                }

                *outPoint = phantomPoints.advanceHeight;
                return true;
            }

            default:
            {
                return false;
            }
        }
    }

    static bool GlyphPoint_ResolveLogicalIndex(const GlyphOutline& outline, const GlyphPhantomPoints& phantomPoints, u32 pointIndex, GlyphOutlinePoint* outPoint) {
        if(outPoint == nullptr) {
            return false;
        }

        const u32 realPointCount = static_cast<u32>(outline.points.size());

        if(pointIndex < realPointCount) {
            *outPoint = outline.points[pointIndex];
            return true;
        }

        return GlyphPhantomPoints_ResolveIndex(phantomPoints, pointIndex - realPointCount, outPoint);
    }

    static bool CompositeGlyph_ResolveParentPoint(const GlyphOutline& partialOutline, const GlyphPhantomPoints& phantomPoints, u32 finalRealPointCount, u32 pointIndex, GlyphOutlinePoint* outPoint) {
        if(outPoint == nullptr) {
            return false;
        }

        if(pointIndex < finalRealPointCount) {
            if(pointIndex >= partialOutline.points.size()) {
                return false;
            }

            *outPoint = partialOutline.points[pointIndex];
            return true;
        }

        return GlyphPhantomPoints_ResolveIndex(phantomPoints, pointIndex - finalRealPointCount, outPoint);
    }

    static bool CompositeGlyph_Resolve(GlyfTable* table, u32 glyphIndex, u32 depth) {
        if(table == nullptr) {
            return false;
        }

        if(glyphIndex >= table->headers.size() || glyphIndex >= table->resolveStates.size()) {
            return false;
        }

        if(depth > kMaxCompositeResolveDepth) {
            std::printf("Font glyf error: composite glyph resolution exceeded maximum depth at glyph %u.\n", glyphIndex);
            return false;
        }

        GlyphResolveState& state = table->resolveStates[glyphIndex];

        if(state == GlyphResolveState::Resolved) {
            return true;
        }

        if(state == GlyphResolveState::Resolving) {
            std::printf("Font glyf error: composite glyph cycle detected at glyph %u.\n", glyphIndex);
            return false;
        }

        const GlyphHeader& header = table->headers[glyphIndex];

        if(header.numContours >= 0) {
            state = GlyphResolveState::Resolved;
            return true;
        }

        state = GlyphResolveState::Resolving;
        CompositeGlyph& composite = table->compositeGlyphs[glyphIndex];

        composite.resolvedOutline.points.clear();
        composite.resolvedOutline.segments.clear();
        composite.resolvedOutline.contours.clear();

        u32 finalRealPointCount = 0;

        for(u32 componentIndex = 0; componentIndex < composite.components.size(); ++componentIndex) {
            const CompositeGlyphComponent& component = composite.components[componentIndex];

            if(component.glyphIndex >= table->headers.size()) {
                std::printf("Font glyf error: composite glyph %u references invalid glyph %u.\n", glyphIndex, component.glyphIndex);
                state = GlyphResolveState::Unresolved;
                return false;
            }

            if(!CompositeGlyph_Resolve(table, component.glyphIndex, depth + 1u)) {
                std::printf("Font glyf error: failed to resolve component glyph %u for composite glyph %u.\n", component.glyphIndex, glyphIndex);
                state = GlyphResolveState::Unresolved;
                return false;
            }
            const GlyphOutline* componentOutline = GlyfTable_GetResolvedOutlineInternal(*table, component.glyphIndex);

            if(componentOutline == nullptr) {
                state = GlyphResolveState::Unresolved;
                return false;
            }
            const u64 newPointCount = static_cast<u64>(finalRealPointCount) + componentOutline->points.size();

            if(newPointCount > UINT32_MAX) {
                std::printf("Font glyf error: composite glyph %u has too many resolved points.\n", glyphIndex);
                state = GlyphResolveState::Unresolved;
                return false;
            }
            finalRealPointCount = static_cast<u32>(newPointCount);
        }

        for(u32 componentIndex = 0; componentIndex < composite.components.size(); ++componentIndex) {
            const CompositeGlyphComponent& component = composite.components[componentIndex];

            const u32 componentGlyphIndex = component.glyphIndex;

            if(componentGlyphIndex >= table->headers.size()) {
                std::printf("Font glyf error: composite glyph %u references invalid glyph %u.\n", glyphIndex, componentGlyphIndex);
                state = GlyphResolveState::Unresolved;
                return false;
            }

            const GlyphOutline* componentOutline = GlyfTable_GetResolvedOutlineInternal(*table, componentGlyphIndex);

            if(componentOutline == nullptr) {
                state = GlyphResolveState::Unresolved;
                return false;
            }

            GlyphTransform resolvedTransform = component.transform;

            if(component.positioningMode == CompositePositioningMode::PointMatch) {
                const GlyphPhantomPoints* childPhantomPoints = GlyfTable_GetPhantomPointsInternal(*table, componentGlyphIndex);

                if(childPhantomPoints == nullptr) {
                    std::printf("Font glyf error: failed to retrieve phantom points for component glyph %u.\n", componentGlyphIndex);
                    state = GlyphResolveState::Unresolved;
                    return false;
                }

                GlyphOutlinePoint parentPoint = {};

                if(!CompositeGlyph_ResolveParentPoint(
                    composite.resolvedOutline,
                    composite.phantomPoints,
                    finalRealPointCount,
                    component.parentPointIndex,
                    &parentPoint)) {
                    std::printf(
                        "Font glyf error: composite glyph %u references invalid, unavailable, or not-yet-incorporated parent point %u.\n",
                        glyphIndex,
                        component.parentPointIndex);

                    state = GlyphResolveState::Unresolved;
                    return false;
                }

                GlyphOutlinePoint childPoint = {};

                if(!GlyphPoint_ResolveLogicalIndex(
                    *componentOutline,
                    *childPhantomPoints,
                    component.componentPointIndex,
                    &childPoint)) {
                    std::printf(
                        "Font glyf error: component glyph %u references invalid or unavailable logical point %u.\n",
                        componentGlyphIndex,
                        component.componentPointIndex);

                    state = GlyphResolveState::Unresolved;
                    return false;
                }

                GlyphTransform linearTransform = resolvedTransform;

                linearTransform.dx = 0.0f;
                linearTransform.dy = 0.0f;

                const GlyphOutlinePoint transformedChildPoint = GlyphTransform_ApplyPoint(linearTransform, childPoint);

                resolvedTransform.dx = parentPoint.x - transformedChildPoint.x;
                resolvedTransform.dy = parentPoint.y - transformedChildPoint.y;
            }

            if(!GlyphOutline_AppendTransformed(&composite.resolvedOutline, *componentOutline, resolvedTransform)) {
                std::printf("Font glyf error: failed to append component %u while resolving glyph %u.\n", componentIndex, glyphIndex);
                state = GlyphResolveState::Unresolved;
                return false;
            }

        }
        state = GlyphResolveState::Resolved;

        return true;
    }

    bool GlyfTable_Parse(const FontFile& file, const TableRecord& record, const LocaTable& loca, u16 numGlyphs,
        const HmtxTable& hmtx, const VmtxTable* vmtx, GlyfTable* outTable) {

        if(outTable == nullptr) {
            std::printf("Font glyf error: output table is null.\n");
            return false;
        }

        *outTable = {};

        if(file.data == nullptr) {
            std::printf("Font glyf error: font file has no data.\n");
            return false;
        }

        if(numGlyphs == 0) {
            std::printf("Font glyf error: glyph count is zero.\n");
            return false;
        }

        if(loca.offsets.size() != static_cast<u32>(numGlyphs) + 1u) {
            std::printf(
                "Font glyf error: loca contains %llu entries, but %u glyphs require %u entries.\n",
                static_cast<unsigned long long>(loca.offsets.size()),
                numGlyphs,
                static_cast<u32>(numGlyphs) + 1u);

            return false;
        }

        if(hmtx.metrics.size() != numGlyphs) {
            std::printf(
                "Font glyf error: hmtx contains %llu metrics, but the font contains %u glyphs.\n",
                static_cast<unsigned long long>(hmtx.metrics.size()),
                numGlyphs);

            return false;
        }

        if(vmtx != nullptr && vmtx->metrics.size() != numGlyphs) {
            std::printf(
                "Font glyf error: vmtx contains %llu metrics, but the font contains %u glyphs.\n",
                static_cast<unsigned long long>(vmtx->metrics.size()),
                numGlyphs);

            return false;
        }

        const u64 tableOffset = record.offset;

        const u64 tableLength = record.length;

        if(tableOffset > file.size || tableLength > file.size - tableOffset) {
            std::printf("Font glyf error: table lies outside file bounds.\n");
            return false;
        }

        // Validate the final normalized loca offset against glyf.
        // All earlier offsets are nondecreasing, so validating the
        // last entry proves none can exceed this value.
        const u32 finalGlyphOffset = loca.offsets[loca.offsets.size() - 1u];

        if(finalGlyphOffset > tableLength) {
            std::printf(
                "Font glyf error: final loca offset %u exceeds glyf table length %llu.\n",
                finalGlyphOffset,
                static_cast<unsigned long long>(tableLength));

            return false;
        }

        const u8* tableData = file.data + tableOffset;

        GlyfTable table = {};

        table.headers.resize(numGlyphs);
        table.hasData.resize(numGlyphs);
        table.simpleGlyphs.resize(numGlyphs);
        table.compositeGlyphs.resize(numGlyphs);
        table.resolveStates.resize(numGlyphs);

        for(u32 glyphIndex = 0; glyphIndex < numGlyphs; ++glyphIndex) {
            u32 glyphOffset = 0;
            u32 glyphLength = 0;

            if(!LocaTable_GetGlyphRange(loca, glyphIndex, &glyphOffset, &glyphLength)) {
                std::printf("Font glyf error: failed to retrieve glyph range for glyph %u.\n", glyphIndex);
                return false;
            }

            if(glyphLength == 0) {
                table.hasData[glyphIndex] = 0;

                // An empty glyph still has metrics. Its header remains
                // zero-initialized, which is sufficient to construct
                // horizontal and optional vertical phantom points.
                SimpleGlyph& emptyGlyph = table.simpleGlyphs[glyphIndex];

                const HorizontalMetric& horizontalMetric = hmtx.metrics[glyphIndex];

                const VerticalMetric* verticalMetric = nullptr;

                if(vmtx != nullptr) {
                    verticalMetric = &vmtx->metrics[glyphIndex];
                }

                if(!GlyphPhantomPoints_Build(table.headers[glyphIndex], horizontalMetric, verticalMetric, &emptyGlyph.phantomPoints)) {
                    std::printf("Font glyf error: failed to build phantom points for empty glyph %u.\n", glyphIndex);
                    return false;
                }

                continue;
            }

            if(glyphOffset > tableLength || glyphLength > tableLength - glyphOffset) {
                std::printf("Font glyf error: glyph %u extends beyond the 'glyf' table.\n", glyphIndex);
                return false;
            }

            if(glyphLength < kGlyphHeaderSize) {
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

            const HorizontalMetric& horizontalMetric = hmtx.metrics[glyphIndex];
            const VerticalMetric* verticalMetric = nullptr;

            if(vmtx != nullptr) {
                verticalMetric = &vmtx->metrics[glyphIndex];
            }

            if(header.numContours >= 0) {
                SimpleGlyph& simpleGlyph = table.simpleGlyphs[glyphIndex];

                if(header.numContours > 0) {
                    if(!SimpleGlyph_Parse(glyphData, glyphLength, header, &simpleGlyph)) {
                        std::printf("Font glyf error: failed to parse simple glyph %u.\n", glyphIndex);
                        return false;
                    }
                }

                // Zero-contour glyphs contain no drawable outline,
                // but still possess horizontal and potentially
                // vertical phantom points.
                if(!GlyphPhantomPoints_Build(header, horizontalMetric, verticalMetric, &simpleGlyph.phantomPoints)) {
                    std::printf("Font glyf error: failed to build phantom points for simple glyph %u.\n", glyphIndex);
                    return false;
                }
            }
            else {
                CompositeGlyph& compositeGlyph = table.compositeGlyphs[glyphIndex];

                if(!CompositeGlyph_Parse(glyphData, glyphLength, numGlyphs, &compositeGlyph)) {
                    std::printf("Font glyf error: failed to parse composite glyph %u.\n", glyphIndex);
                    return false;
                }

                if(!GlyphPhantomPoints_Build(header, horizontalMetric, verticalMetric, &compositeGlyph.phantomPoints)) {
                    std::printf("Font glyf error: failed to build phantom points for composite glyph %u.\n", glyphIndex);
                    return false;
                }
            }
        }

        for(u32 glyphIndex = 0; glyphIndex < numGlyphs; ++glyphIndex) {
            if(table.hasData[glyphIndex] == 0) {
                table.resolveStates[glyphIndex] = GlyphResolveState::Resolved;
                continue;
            }

            if(!CompositeGlyph_Resolve(&table, glyphIndex, 0)) {
                std::printf("Font glyf error: failed to resolve glyph outline %u.\n", glyphIndex);
                return false;
            }
        }

        *outTable = std::move(table);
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

    bool GlyfTable_GetResolvedOutline(const GlyfTable& table, u32 glyphIndex, const GlyphOutline** outOutline) {
        if(outOutline == nullptr) {
            return false;
        }

        *outOutline = nullptr;

        if(glyphIndex >= table.headers.size() || glyphIndex >= table.hasData.size() || glyphIndex >= table.resolveStates.size()) {
            return false;
        }

        if(table.hasData[glyphIndex] == 0) {
            return false;
        }

        if(table.resolveStates[glyphIndex] != GlyphResolveState::Resolved) {
            return false;
        }

        const GlyphHeader& header = table.headers[glyphIndex];

        if(header.numContours >= 0) {
            if(glyphIndex >= table.simpleGlyphs.size())
                return false;

            *outOutline = &table.simpleGlyphs[glyphIndex].outline;
        }
        else {
            if(glyphIndex >= table.compositeGlyphs.size())
                return false;

            *outOutline = &table.compositeGlyphs[glyphIndex].resolvedOutline;
        }

        return true;
    }
}