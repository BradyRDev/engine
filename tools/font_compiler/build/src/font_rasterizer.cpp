#include "font_rasterizer.h"

#include <glyf_table.h>
#include <core/math.h>
#include <utility>

namespace Font {

    static constexpr u32 MAX_SUPERSAMPLING = 8;
    static constexpr u32 MAX_BITMAP_DIMENSION = 4096;

    static constexpr u64 MAX_BITMAP_PIXELS = 4096ull * 4096ull;
    static constexpr u64 MAX_COVERAGE_EDGE_TESTS = 1000000000ull;

    static constexpr u32 MAX_PIXEL_SIZE = 4096;

    static constexpr f32 MIN_CURVE_TOLERANCE = 0.0001f;
    static constexpr f32 MAX_CURVE_TOLERANCE = 1.0f;

    static constexpr u32 MAX_CURVE_DEPTH = 12;
    static constexpr u32 MAX_RASTER_EDGES = 65536;

    static constexpr f32 MAX_OUTLINE_COORDINATE = 65536.0f;

    struct RasterPoint {
        f32 x = 0.0f;
        f32 y = 0.0f;
    };

    struct RasterEdge {
        RasterPoint start;
        RasterPoint end;
    };

    struct RasterBounds {
        i32 minX = 0;
        i32 minY = 0;
        i32 maxX = 0;
        i32 maxY = 0;
    };

    struct OutlineBounds {
        f64 minX = 0.0;
        f64 minY = 0.0;

        f64 maxX = 0.0;
        f64 maxY = 0.0;

        bool initialized = false;
    };

    struct RasterTransform {
        f64 scale = 1.0f;

        i32 originX = 0;
        i32 originY = 0;
    };

    static RasterPoint TransformPoint(const GlyphOutlinePoint& point, const RasterTransform& transform) {
        const f64 x = point.x * transform.scale - transform.originX;
        const f64 y = transform.originY - point.y * transform.scale;

        return { static_cast<f32>(x), static_cast<f32>(y) };
    }

    static bool CalculateBounds(const OutlineBounds& outlineBounds, f64 scale, RasterBounds& outBounds) {

        if(!outlineBounds.initialized)
            return false;

        if(!Math::IsFinite(scale) || scale <= 0.0)
            return false;

        const f64 minX = Math::Floor(outlineBounds.minX * scale);
        const f64 minY = Math::Floor(outlineBounds.minY * scale);

        const f64 maxX = Math::Ceil(outlineBounds.maxX * scale);
        const f64 maxY = Math::Ceil(outlineBounds.maxY * scale);

        if(!Math::IsFinite(minX) || !Math::IsFinite(minY) || !Math::IsFinite(maxX) || !Math::IsFinite(maxY)) {
            return false;
        }

        if(minX > maxX || minY > maxY)
            return false;

        constexpr f64 minI32 = -2147483648.0;
        constexpr f64 maxI32 = 2147483647.0;

        if(minX < minI32 || minX > maxI32 ||
            minY < minI32 || minY > maxI32 ||
            maxX < minI32 || maxX > maxI32 ||
            maxY < minI32 || maxY > maxI32) {
            return false;
        }

        const f64 width = maxX - minX;
        const f64 height = maxY - minY;

        if(width > static_cast<f64>(MAX_BITMAP_DIMENSION) || height > static_cast<f64>(MAX_BITMAP_DIMENSION)) {
            return false;
        }

        outBounds.minX = static_cast<i32>(minX);
        outBounds.minY = static_cast<i32>(minY);

        outBounds.maxX = static_cast<i32>(maxX);
        outBounds.maxY = static_cast<i32>(maxY);

        return true;
    }

    static RasterPoint Midpoint(const RasterPoint& a, const RasterPoint& b) {
        return { (a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f };
    }

    static bool IsCurveFlat(const RasterPoint& p0, const RasterPoint& p1, const RasterPoint& p2, f32 tolerance) {
        const f32 dx = p0.x - 2.0f * p1.x + p2.x;
        const f32 dy = p0.y - 2.0f * p1.y + p2.y;

        const f32 deviationSquared = dx * dx + dy * dy;
        const f32 toleranceSquared = tolerance * tolerance;

        return deviationSquared <= 16.0f * toleranceSquared;
    }    

    static bool FlattenQuadratic(const RasterPoint& p0, const RasterPoint& p1, const RasterPoint& p2, f32 tolerance, u32 depth, Container::Array<RasterEdge>& edges) {
        if(IsCurveFlat(p0, p1, p2, tolerance)) {

            if(edges.size() >= MAX_RASTER_EDGES)
                return false;

            edges.push_back({ p0, p2 });
            return true;
        }

        if(depth >= MAX_CURVE_DEPTH)
            return false;

        const RasterPoint a = Midpoint(p0, p1);
        const RasterPoint b = Midpoint(p1, p2);
        const RasterPoint m = Midpoint(a, b);

        if(!FlattenQuadratic(p0, a, m, tolerance, depth + 1, edges)) {
            return false;
        }

        if(!FlattenQuadratic(m, b, p2, tolerance, depth + 1, edges)) {
            return false;
        }

        return true;
    }

    static bool FlattenOutline(const GlyphOutline& outline, const RasterTransform& transform, f32 tolerance, Container::Array<RasterEdge>& edges) {
        for(u64 i = 0; i < outline.segments.size(); ++i) {
            const GlyphSegment& segment = outline.segments[i];

            const RasterPoint start = TransformPoint(segment.start, transform);
            const RasterPoint end = TransformPoint(segment.end, transform);

            if(segment.type == GlyphSegmentType::Line) {
                if(edges.size() >= MAX_RASTER_EDGES)
                    return false;

                edges.push_back({ start, end });
            }
            else if(segment.type == GlyphSegmentType::Quadratic) {
                const RasterPoint control = TransformPoint(segment.control, transform);

                if(!FlattenQuadratic(start, control, end, tolerance, 0, edges)) {
                    return false;
                }
            }
            else {
                return false;
            }
        }
        return true;
    }

    static bool IsPointInside(const Container::Array<RasterEdge>& edges, f32 x, f32 y) {
        i32 winding = 0;

        for(u64 i = 0; i < edges.size(); ++i) {
            const RasterEdge& edge = edges[i];

            const RasterPoint& a = edge.start;
            const RasterPoint& b = edge.end;

            // Horizontal edges do not affect winding.
            if(a.y == b.y)
                continue;

            // Use a half-open interval to avoid counting
            // shared vertices twice.
            const bool crosses = (a.y <= y && b.y > y) || (b.y <= y && a.y > y);

            if(!crosses)
                continue;

            const f32 t = (y - a.y) / (b.y - a.y);
            const f32 intersectionX = a.x + t * (b.x - a.x);

            // Our ray extends toward positive X.
            if(intersectionX <= x)
                continue;

            if(b.y > a.y)
                ++winding;
            else
                --winding;
        }

        return winding != 0;
    }

    static u8 CalculatePixelCoverage(const Container::Array<RasterEdge>& edges, u32 x, u32 y, u32 supersampling) {
        const f32 invSamples = 1.0f / static_cast<f32>(supersampling);

        const u32 totalSamples = supersampling * supersampling;

        u32 coveredSamples = 0;

        for(u32 sy = 0; sy < supersampling; ++sy) {

            const f32 sampleY = static_cast<f32>(y) + (static_cast<f32>(sy) + 0.5f) * invSamples;

            for(u32 sx = 0; sx < supersampling; ++sx) {

                const f32 sampleX = static_cast<f32>(x) + (static_cast<f32>(sx) + 0.5f) * invSamples;

                if(IsPointInside(edges, sampleX, sampleY))
                    ++coveredSamples;
            }
        }

        return static_cast<u8>((coveredSamples * 255u + totalSamples / 2u) / totalSamples);
    }

    static bool RasterizeEdges(const Container::Array<RasterEdge>& edges, u32 width, u32 height, u32 supersampling, Container::Array<u8>& pixels) {
        if(supersampling == 0 || supersampling > MAX_SUPERSAMPLING) {
            return false;
        }

        if(width > MAX_BITMAP_DIMENSION || height > MAX_BITMAP_DIMENSION) {
            return false;
        }

        const u64 pixelCount = static_cast<u64>(width) * height;

        if(pixelCount > MAX_BITMAP_PIXELS)
            return false;

        const u64 sampleCount = pixelCount * supersampling * supersampling;

        // Limit the worst-case number of edge tests.
        if(edges.size() != 0 && sampleCount > MAX_COVERAGE_EDGE_TESTS / edges.size()) {
            return false;
        }

        pixels.resize(pixelCount);

        for(u32 y = 0; y < height; ++y) {
            for(u32 x = 0; x < width; ++x) {

                const u64 index = static_cast<u64>(y) * width + x;

                pixels[index] = CalculatePixelCoverage(edges, x, y, supersampling);
            }
        }

        return true;
    }

    static bool ValidateRasterDesc(const FontRasterDesc& desc) {
        if(desc.pixelSize == 0 || desc.pixelSize > MAX_PIXEL_SIZE) {
            return false;
        }

        if(desc.supersampling == 0 || desc.supersampling > MAX_SUPERSAMPLING) {
            return false;
        }

        if(!Math::IsFinite(desc.curveTolerance))
            return false;

        if(desc.curveTolerance < MIN_CURVE_TOLERANCE || desc.curveTolerance > MAX_CURVE_TOLERANCE) {
            return false;
        }

        return true;
    }

    static bool IsValidOutlinePoint(const GlyphOutlinePoint& point) {
        return Math::IsFinite(point.x) && Math::IsFinite(point.y) && Math::Abs(point.x) <= MAX_OUTLINE_COORDINATE && Math::Abs(point.y) <= MAX_OUTLINE_COORDINATE;
    }

    static bool AreOutlinePointsEqual(const GlyphOutlinePoint& a, const GlyphOutlinePoint& b) {
        return a.x == b.x && a.y == b.y;
    }

    static bool ValidateOutlineSegment(const GlyphSegment& segment) {
        if(!IsValidOutlinePoint(segment.start) || !IsValidOutlinePoint(segment.end)) {
            return false;
        }

        switch(segment.type) {

            case GlyphSegmentType::Line:
                return true;

            case GlyphSegmentType::Quadratic:
                return IsValidOutlinePoint(segment.control);

            default:
                return false;
        }
    }

    static void ExpandOutlineBounds(OutlineBounds& bounds, f64 x, f64 y) {

        if(!bounds.initialized) {
            bounds.minX = x;
            bounds.minY = y;

            bounds.maxX = x;
            bounds.maxY = y;

            bounds.initialized = true;
            return;
        }

        if(x < bounds.minX)
            bounds.minX = x;

        if(y < bounds.minY)
            bounds.minY = y;

        if(x > bounds.maxX)
            bounds.maxX = x;

        if(y > bounds.maxY)
            bounds.maxY = y;
    }

    static f64 EvaluateQuadratic(f64 p0, f64 p1, f64 p2, f64 t) {

        const f64 invT = 1.0 - t;

        const f64 a = invT * p0 + t * p1;
        const f64 b = invT * p1 + t * p2;

        return invT * a + t * b;
    }

    static bool FindQuadraticExtremum(f64 p0, f64 p1, f64 p2, f64& outT) {

        const f64 denominator = p0 - 2.0 * p1 + p2;

        if(denominator == 0.0)
            return false;

        const f64 t = (p0 - p1) / denominator;

        if(t <= 0.0 || t >= 1.0)
            return false;

        outT = t;

        return true;
    }

    static void ExpandSegmentBounds(OutlineBounds& bounds, const GlyphSegment& segment) {

        ExpandOutlineBounds(bounds, segment.start.x, segment.start.y);
        ExpandOutlineBounds(bounds, segment.end.x, segment.end.y);

        if(segment.type != GlyphSegmentType::Quadratic)
            return;

        const f64 x0 = segment.start.x;
        const f64 y0 = segment.start.y;

        const f64 x1 = segment.control.x;
        const f64 y1 = segment.control.y;

        const f64 x2 = segment.end.x;
        const f64 y2 = segment.end.y;

        f64 t = 0.0;

        // Interior X extremum.
        if(FindQuadraticExtremum(x0, x1, x2, t)) {
            ExpandOutlineBounds(bounds, EvaluateQuadratic(x0, x1, x2, t), EvaluateQuadratic(y0, y1, y2, t));
        }

        // Interior Y extremum.
        if(FindQuadraticExtremum(y0, y1, y2, t)) {
            ExpandOutlineBounds(bounds, EvaluateQuadratic(x0, x1, x2, t), EvaluateQuadratic(y0, y1, y2, t));
        }
    }

    static bool ValidateOutline(const GlyphOutline& outline, OutlineBounds& outBounds) {

        const u64 segmentCount = outline.segments.size();
        const u64 contourCount = outline.contours.size();

        OutlineBounds bounds = {};

        u64 expectedFirstSegment = 0;

        for(u64 i = 0; i < contourCount; ++i) {
            const GlyphContour& contour = outline.contours[i];

            const u64 first = contour.firstSegment;
            const u64 count = contour.segmentCount;

            if(first != expectedFirstSegment)
                return false;

            if(first > segmentCount)
                return false;

            if(count > segmentCount - first)
                return false;

            // Single-point contours may have no segments.
            if(count == 0)
                continue;

            const u64 end = first + count;

            for(u64 j = first; j < end; ++j) {
                const GlyphSegment& segment = outline.segments[j];

                if(!ValidateOutlineSegment(segment))
                    return false;

                if(j > first) {
                    const GlyphSegment& previous = outline.segments[j - 1];

                    if(!AreOutlinePointsEqual(
                        previous.end, segment.start)) {
                        return false;
                    }
                }

                // Expand bounds using validated geometry.
                ExpandSegmentBounds(bounds, segment);
            }

            const GlyphSegment& firstSegment = outline.segments[first];
            const GlyphSegment& lastSegment = outline.segments[end - 1];

            if(!AreOutlinePointsEqual(lastSegment.end, firstSegment.start)) {
                return false;
            }

            expectedFirstSegment = end;
        }

        if(expectedFirstSegment != segmentCount)
            return false;

        outBounds = bounds;

        return true;
    }

    // temp test
    static bool TestCurveFlatness() {
        const f32 tolerance = 0.25f;

        // Test 1: Collinear curve with overshoot
        if(IsCurveFlat(
            { 0.0f, 0.0f },
            { 20.0f, 0.0f },
            { 10.0f, 0.0f },
            tolerance)) {
            return false;
        }

        // Test 2: Perfectly straight quadratic
        if(!IsCurveFlat(
            { 0.0f, 0.0f },
            { 5.0f, 0.0f },
            { 10.0f, 0.0f },
            tolerance)) {
            return false;
        }

        // Test 3: Clearly curved quadratic
        if(IsCurveFlat(
            { 0.0f, 0.0f },
            { 5.0f, 10.0f },
            { 10.0f, 0.0f },
            tolerance)) {
            return false;
        }

        return true;
    }

    static bool TestWinding() {
        Container::Array<RasterEdge> edges;

        // A simple 10x10 square.
        edges.push_back({ { 0.0f, 0.0f },{ 10.0f, 0.0f } });
        edges.push_back({ { 10.0f, 0.0f },{ 10.0f, 10.0f } });
        edges.push_back({ { 10.0f, 10.0f },{ 0.0f, 10.0f } });
        edges.push_back({ { 0.0f, 10.0f },{ 0.0f, 0.0f } });

        // Inside.
        if(!IsPointInside(edges, 5.0f, 5.0f))
            return false;

        // Outside.
        if(IsPointInside(edges, 15.0f, 5.0f))
            return false;

        if(IsPointInside(edges, -5.0f, 5.0f))
            return false;

        // Above and below.
        if(IsPointInside(edges, 5.0f, -5.0f))
            return false;

        if(IsPointInside(edges, 5.0f, 15.0f))
            return false;

        return true;
    }

    static bool TestWindingHole() {
        Container::Array<RasterEdge> edges;

        // Outer contour (clockwise).
        edges.push_back({ { 0.0f, 0.0f },{ 10.0f, 0.0f } });
        edges.push_back({ { 10.0f, 0.0f },{ 10.0f, 10.0f } });
        edges.push_back({ { 10.0f, 10.0f },{ 0.0f, 10.0f } });
        edges.push_back({ { 0.0f, 10.0f },{ 0.0f, 0.0f } });

        // Inner contour (counterclockwise).
        edges.push_back({ { 3.0f, 3.0f },{ 3.0f, 7.0f } });
        edges.push_back({ { 3.0f, 7.0f },{ 7.0f, 7.0f } });
        edges.push_back({ { 7.0f, 7.0f },{ 7.0f, 3.0f } });
        edges.push_back({ { 7.0f, 3.0f },{ 3.0f, 3.0f } });

        // Center of the hole.
        if(IsPointInside(edges, 5.0f, 5.0f))
            return false;

        // Inside the surrounding filled region.
        if(!IsPointInside(edges, 1.0f, 5.0f))
            return false;

        if(!IsPointInside(edges, 9.0f, 5.0f))
            return false;

        if(!IsPointInside(edges, 5.0f, 1.0f))
            return false;

        if(!IsPointInside(edges, 5.0f, 9.0f))
            return false;

        // Outside both contours.
        if(IsPointInside(edges, 12.0f, 5.0f))
            return false;

        return true;
    }

    static bool TestWindingOverlap() {
        Container::Array<RasterEdge> edges;

        // First square (clockwise).
        edges.push_back({ { 0.0f, 0.0f },{ 10.0f, 0.0f } });
        edges.push_back({ { 10.0f, 0.0f },{ 10.0f, 10.0f } });
        edges.push_back({ { 10.0f, 10.0f },{ 0.0f, 10.0f } });
        edges.push_back({ { 0.0f, 10.0f },{ 0.0f, 0.0f } });

        // Second square (clockwise).
        edges.push_back({ { 5.0f, 0.0f },{ 15.0f, 0.0f } });
        edges.push_back({ { 15.0f, 0.0f },{ 15.0f, 10.0f } });
        edges.push_back({ { 15.0f, 10.0f },{ 5.0f, 10.0f } });
        edges.push_back({ { 5.0f, 10.0f },{ 5.0f, 0.0f } });

        // Inside only the first square.
        if(!IsPointInside(edges, 2.0f, 5.0f))
            return false;

        // Inside only the second square.
        if(!IsPointInside(edges, 12.0f, 5.0f))
            return false;

        // Inside both squares (winding = 2).
        if(!IsPointInside(edges, 7.0f, 5.0f))
            return false;

        // Outside both squares.
        if(IsPointInside(edges, 17.0f, 5.0f))
            return false;

        return true;
    }

    static bool TestPixelCoverage() {
        Container::Array<RasterEdge> edges;

        edges.push_back({ { 0.0f, 0.0f },{ 1.0f, 0.0f } });
        edges.push_back({ { 1.0f, 0.0f },{ 1.0f, 1.0f } });
        edges.push_back({ { 1.0f, 1.0f },{ 0.0f, 1.0f } });
        edges.push_back({ { 0.0f, 1.0f },{ 0.0f, 0.0f } });

        // Fully covered pixel.
        if(CalculatePixelCoverage(edges, 0, 0, 4) != 255)
            return false;

        // Completely uncovered pixels.
        if(CalculatePixelCoverage(edges, 1, 0, 4) != 0)
            return false;

        if(CalculatePixelCoverage(edges, 0, 1, 4) != 0)
            return false;

        return true;
    }

    static bool TestPartialCoverage() {
        Container::Array<RasterEdge> edges;

        edges.push_back({ { 0.0f, 0.0f },{ 0.5f, 0.0f } });
        edges.push_back({ { 0.5f, 0.0f },{ 0.5f, 1.0f } });
        edges.push_back({ { 0.5f, 1.0f },{ 0.0f, 1.0f } });
        edges.push_back({ { 0.0f, 1.0f },{ 0.0f, 0.0f } });

        if(CalculatePixelCoverage(edges, 0, 0, 4) != 128)
            return false;

        return true;
    }

    static bool TestRasterizeEdges() {
        Container::Array<RasterEdge> edges;

        edges.push_back({ { 0.0f, 0.0f },{ 1.5f, 0.0f } });
        edges.push_back({ { 1.5f, 0.0f },{ 1.5f, 2.0f } });
        edges.push_back({ { 1.5f, 2.0f },{ 0.0f, 2.0f } });
        edges.push_back({ { 0.0f, 2.0f },{ 0.0f, 0.0f } });

        Container::Array<u8> pixels;

        if(!RasterizeEdges(edges, 3, 3, 4, pixels))
            return false;

        if(pixels.size() != 9)
            return false;

        const u8 expected[] = {
            255, 128, 0,
            255, 128, 0,
              0,   0, 0
        };

        for(u32 i = 0; i < 9; ++i) {
            if(pixels[i] != expected[i])
                return false;
        }

        return true;
    }

    /////////////////////////////////////

	bool FontRasterizer_Rasterize(const ParsedFont& font, u32 glyphIndex, const FontRasterDesc& desc, FontGlyphBitmap* outBitmap) {
        if(!outBitmap)
            return false;

        if(!ValidateRasterDesc(desc))
            return false;

        if(font.head.unitsPerEm < 16 || font.head.unitsPerEm > 16384) {
            return false;
        }

        if(glyphIndex >= font.maxp.numGlyphs)
            return false;

        if(glyphIndex >= font.glyf.headers.size() || glyphIndex >= font.glyf.hasData.size() || glyphIndex >= font.hmtx.metrics.size()) {
            return false;
        }

        const f64 scale = static_cast<f64>(desc.pixelSize) / static_cast<f64>(font.head.unitsPerEm);

        FontGlyphBitmap bitmap = {};
        bitmap.glyphIndex = glyphIndex;

        const HorizontalMetric& metric = font.hmtx.metrics[glyphIndex];

        bitmap.advanceX = static_cast<f32>(metric.advanceWidth * scale);

        // Glyphs without outline data still have metrics.
        if(!font.glyf.hasData[glyphIndex]) {
            *outBitmap = std::move(bitmap);
            return true;
        }

        const GlyphOutline* outline = nullptr;

        if(!GlyfTable_GetResolvedOutline(
            font.glyf, glyphIndex, &outline)) {
            return false;
        }

        if(!outline)
            return false;

        // Basic sanity validation of declared bounds.
        const GlyphHeader& header = font.glyf.headers[glyphIndex];

        if(header.xMin > header.xMax || header.yMin > header.yMax) {
            return false;
        }

        // Validate geometry and calculate its actual bounds.
        OutlineBounds outlineBounds = {};

        if(!ValidateOutline(*outline, outlineBounds))
            return false;

        // No drawable segments.
        if(!outlineBounds.initialized) {
            *outBitmap = std::move(bitmap);
            return true;
        }

        // Derive pixel bounds from the resolved geometry.
        RasterBounds bounds = {};

        if(!CalculateBounds(outlineBounds, scale, bounds))
            return false;

        bitmap.width = static_cast<u32>(static_cast<i64>(bounds.maxX) - bounds.minX);
        bitmap.height = static_cast<u32>(static_cast<i64>(bounds.maxY) - bounds.minY);

        bitmap.bearingX = bounds.minX;
        bitmap.bearingY = bounds.maxY;

        if(bitmap.width == 0 || bitmap.height == 0) {
            bitmap.width = 0;
            bitmap.height = 0;

            *outBitmap = std::move(bitmap);
            return true;
        }

        RasterTransform transform = {};

        transform.scale = scale;
        transform.originX = bounds.minX;
        transform.originY = bounds.maxY;

        Container::Array<RasterEdge> edges;

        if(!FlattenOutline(*outline, transform, desc.curveTolerance, edges)) {
            return false;
        }

        if(!RasterizeEdges(edges, bitmap.width, bitmap.height, desc.supersampling, bitmap.pixels)) {
            return false;
        }

        *outBitmap = std::move(bitmap);

        return true;
	}

}