#include "font_builder.h"
#include "font_glyph_selection.h"
#include "font_rasterizer.h"
#include "font_bitmap.h"
#include "core/math.h"


#include <limits>


namespace Font {

    // Rasterizer Tests

    struct RasterTestCase {
        u32 codePoint;
        const char* name;
        bool expectBitmap;
    };

    struct RasterCoverageStats {
        u64 emptyPixels = 0;
        u64 partialPixels = 0;
        u64 fullPixels = 0;
    };

    static constexpr RasterTestCase RASTER_TEST_CASES[] = {
        { 0x0041, "A",     true },
        { 0x004F, "O",     true },
        { 0x0042, "B",     true },
        { 0x0067, "g",     true },
        { 0x006A, "j",     true },
        { 0x00E9, "eacute", true },
        { 0x0040, "at",    true },
        { 0x0020, "space", false }
    };

    static constexpr u32 RASTER_TEST_SIZES[] = {
        16,
        32,
        64
    };

    static constexpr u32 MAX_PIXEL_SIZE = 4096;
    static constexpr u32 MAX_SUPERSAMPLING = 8;

    static constexpr f32 MIN_CURVE_TOLERANCE = 0.0001f;
    static constexpr f32 MAX_CURVE_TOLERANCE = 1.0f;

    static void InitializeSentinelBitmap(FontGlyphBitmap& bitmap) {
        bitmap.glyphIndex = 123;
        bitmap.width = 2;
        bitmap.height = 2;

        bitmap.bearingX = -5;
        bitmap.bearingY = 10;
        bitmap.advanceX = 15.5f;

        bitmap.pixels.resize(4);

        bitmap.pixels[0] = 10;
        bitmap.pixels[1] = 20;
        bitmap.pixels[2] = 30;
        bitmap.pixels[3] = 40;
    }

    static bool ValidateSentinelBitmap(const FontGlyphBitmap& bitmap) {
        if(bitmap.glyphIndex != 123 ||
            bitmap.width != 2 ||
            bitmap.height != 2 ||
            bitmap.bearingX != -5 ||
            bitmap.bearingY != 10 ||
            bitmap.advanceX != 15.5f) {
            return false;
        }

        if(bitmap.pixels.size() != 4)
            return false;

        return bitmap.pixels[0] == 10 &&
            bitmap.pixels[1] == 20 &&
            bitmap.pixels[2] == 30 &&
            bitmap.pixels[3] == 40;
    }

    static bool ExpectRasterizationFailure(const ParsedFont& font, u32 glyphIndex, const FontRasterDesc& desc) {
        FontGlyphBitmap bitmap;

        InitializeSentinelBitmap(bitmap);

        const u8* originalData = bitmap.pixels.data();

        if(FontRasterizer_Rasterize(font, glyphIndex, desc, &bitmap)) {
            return false;
        }

        // Verify that the original allocation was retained.
        if(bitmap.pixels.data() != originalData)
            return false;

        // Verify that the original contents were retained.
        return ValidateSentinelBitmap(bitmap);
    }

    static bool TestInvalidRasterDesc(const ParsedFont& font, u32 glyphIndex) {
        FontRasterDesc desc = {};

        // Zero pixel size.
        desc.pixelSize = 0;

        if(!ExpectRasterizationFailure(font, glyphIndex, desc))
            return false;

        // Excessive pixel size.
        desc = {};
        desc.pixelSize = MAX_PIXEL_SIZE + 1;

        if(!ExpectRasterizationFailure(font, glyphIndex, desc))
            return false;

        // Zero supersampling.
        desc = {};
        desc.supersampling = 0;

        if(!ExpectRasterizationFailure(font, glyphIndex, desc))
            return false;

        // Excessive supersampling.
        desc = {};
        desc.supersampling = MAX_SUPERSAMPLING + 1;

        if(!ExpectRasterizationFailure(font, glyphIndex, desc))
            return false;

        // Negative curve tolerance.
        desc = {};
        desc.curveTolerance = -0.25f;

        if(!ExpectRasterizationFailure(font, glyphIndex, desc))
            return false;

        // Zero curve tolerance.
        desc = {};
        desc.curveTolerance = 0.0f;

        if(!ExpectRasterizationFailure(font, glyphIndex, desc))
            return false;

        // Below minimum tolerance.
        desc = {};
        desc.curveTolerance = MIN_CURVE_TOLERANCE * 0.5f;

        if(!ExpectRasterizationFailure(font, glyphIndex, desc))
            return false;

        // Above maximum tolerance.
        desc = {};
        desc.curveTolerance = MAX_CURVE_TOLERANCE + 1.0f;

        if(!ExpectRasterizationFailure(font, glyphIndex, desc))
            return false;

        // NaN tolerance.
        desc = {};
        desc.curveTolerance = std::numeric_limits<f32>::quiet_NaN();

        if(!ExpectRasterizationFailure(font, glyphIndex, desc))
            return false;

        // Positive infinity.
        desc = {};
        desc.curveTolerance = std::numeric_limits<f32>::infinity();

        if(!ExpectRasterizationFailure(font, glyphIndex, desc))
            return false;

        // Negative infinity.
        desc = {};
        desc.curveTolerance = -std::numeric_limits<f32>::infinity();

        if(!ExpectRasterizationFailure(font, glyphIndex, desc))
            return false;

        return true;
    }

    static bool TestInvalidGlyphIndex(const ParsedFont& font) {
        const FontRasterDesc desc = {};

        // First index outside the valid glyph range.
        if(!ExpectRasterizationFailure(
            font,
            font.maxp.numGlyphs,
            desc)) {
            return false;
        }

        // Largest possible glyph index.
        if(!ExpectRasterizationFailure(
            font,
            std::numeric_limits<u32>::max(),
            desc)) {
            return false;
        }

        return true;
    }

    static bool TestInvalidFontMetrics() {
        ParsedFont font = {};

        const FontRasterDesc desc = {};

        font.maxp.numGlyphs = 1;

        font.glyf.headers.resize(1);
        font.glyf.hasData.resize(1);
        font.glyf.hasData[0] = 0;

        font.hmtx.metrics.resize(1);
        font.hmtx.metrics[0].advanceWidth = 500;

        // Zero units per em.
        font.head.unitsPerEm = 0;

        if(!ExpectRasterizationFailure(font, 0, desc))
            return false;

        // Below minimum.
        font.head.unitsPerEm = 15;

        if(!ExpectRasterizationFailure(font, 0, desc))
            return false;

        // Above maximum.
        font.head.unitsPerEm = 16385;

        if(!ExpectRasterizationFailure(font, 0, desc))
            return false;

        // Positive control: valid units per em.
        font.head.unitsPerEm = 2048;

        FontGlyphBitmap bitmap;

        if(!FontRasterizer_Rasterize(
            font, 0, desc, &bitmap)) {
            return false;
        }

        return bitmap.glyphIndex == 0 &&
            bitmap.width == 0 &&
            bitmap.height == 0 &&
            bitmap.pixels.size() == 0 &&
            bitmap.advanceX == 7.8125f;
    }

    static bool TestNullRasterOutput(const ParsedFont& font, u32 glyphIndex) {
        const FontRasterDesc desc = {};

        return !FontRasterizer_Rasterize(
            font,
            glyphIndex,
            desc,
            nullptr);
    }

    static bool ValidateTestBitmap(const FontGlyphBitmap& bitmap, bool expectBitmap) {
        if(!Math::IsFinite(bitmap.advanceX))
            return false;

        if(bitmap.advanceX <= 0.0f)
            return false;

        if(!expectBitmap) {
            return bitmap.width == 0 &&
                bitmap.height == 0 &&
                bitmap.pixels.size() == 0;
        }

        if(bitmap.width == 0 || bitmap.height == 0)
            return false;

        const u64 expectedPixelCount =
            static_cast<u64>(bitmap.width) * bitmap.height;

        if(bitmap.pixels.size() != expectedPixelCount)
            return false;

        bool hasCoverage = false;

        for(u64 i = 0; i < bitmap.pixels.size(); ++i) {
            if(bitmap.pixels[i] != 0) {
                hasCoverage = true;
                break;
            }
        }

        return hasCoverage;
    }

    static RasterCoverageStats CalculateCoverageStats(const FontGlyphBitmap& bitmap) {
        RasterCoverageStats stats = {};

        for(u64 i = 0; i < bitmap.pixels.size(); ++i) {

            const u8 coverage = bitmap.pixels[i];

            if(coverage == 0)
                ++stats.emptyPixels;
            else if(coverage == 255)
                ++stats.fullPixels;
            else
                ++stats.partialPixels;
        }

        return stats;
    }

    static bool RunRasterizerDiagnostics(const ParsedFont& font) {
        u32 passed = 0;
        u32 failed = 0;

        printf("\nFont Rasterizer Diagnostics\n");
        printf("---------------------------\n");

        for(const u32 pixelSize : RASTER_TEST_SIZES) {

            FontRasterDesc rasterDesc = {};

            rasterDesc.pixelSize = pixelSize;
            rasterDesc.supersampling = 4;
            rasterDesc.curveTolerance = 0.25f;

            printf("\nPixel size: %u\n", pixelSize);

            for(const RasterTestCase& test : RASTER_TEST_CASES) {

                u32 glyphIndex = 0;

                if(!CmapTable_FindGlyph(
                    font.cmap,
                    test.codePoint,
                    &glyphIndex)) {
                    printf("[FAIL] %s: Glyph not found\n",
                        test.name);

                    ++failed;
                    continue;
                }

                FontGlyphBitmap bitmap;

                if(!FontRasterizer_Rasterize(
                    font,
                    glyphIndex,
                    rasterDesc,
                    &bitmap)) {
                    printf("[FAIL] %s: Rasterization failed\n", test.name);

                    ++failed;
                    continue;
                }

                if(!ValidateTestBitmap(
                    bitmap,
                    test.expectBitmap)) {
                    printf("[FAIL] %s: Invalid bitmap\n",
                        test.name);

                    ++failed;
                    continue;
                }

                const RasterCoverageStats stats =
                    CalculateCoverageStats(bitmap);

                if(test.expectBitmap) {

                    char filename[128] = {};

                    const int length = snprintf(
                        filename,
                        sizeof(filename),
                        "bmp/glyph_%s_%u.bmp",
                        test.name,
                        pixelSize);

                    if(length < 0 ||
                        static_cast<size_t>(length) >=
                        sizeof(filename)) {
                        printf("[FAIL] %s: Invalid filename\n",
                            test.name);

                        ++failed;
                        continue;
                    }

                    if(!FontBitmap_WriteBMP(filename, bitmap)) {
                        printf("[FAIL] %s: BMP export failed\n",
                            test.name);

                        ++failed;
                        continue;
                    }
                }

                printf(
                    "[PASS] %-7s | %3ux%-3u | "
                    "Bearing: (%3d, %3d) | "
                    "Advance: %7.3f\n",
                    test.name,
                    bitmap.width,
                    bitmap.height,
                    bitmap.bearingX,
                    bitmap.bearingY,
                    bitmap.advanceX);

                printf(
                    "       Coverage: Empty=%llu "
                    "Partial=%llu Full=%llu\n",
                    static_cast<unsigned long long>(
                        stats.emptyPixels),
                    static_cast<unsigned long long>(
                        stats.partialPixels),
                    static_cast<unsigned long long>(
                        stats.fullPixels));

                ++passed;
            }
        }

        printf("\nRasterizer Test Summary\n");
        printf("-----------------------\n");
        printf("Passed: %u\n", passed);
        printf("Failed: %u\n", failed);
        printf("Total:  %u\n", passed + failed);

        return failed == 0;
    }

    bool FontRasterizer_RunValidationTests(const ParsedFont& font, u32 glyphIndex) {
        // Positive control using an actual drawable glyph.
        FontGlyphBitmap bitmap;
        const FontRasterDesc desc = {};

        if(!FontRasterizer_Rasterize(
            font, glyphIndex, desc, &bitmap) ||
            bitmap.pixels.size() == 0) {
            return false;
        }

        return TestInvalidRasterDesc(font, glyphIndex) &&
            TestInvalidGlyphIndex(font) &&
            TestNullRasterOutput(font, glyphIndex) &&
            TestInvalidFontMetrics();
    }


    static void InitializeSyntheticGlyph(ParsedFont& font) {
        font.head.unitsPerEm = 2048;
        font.maxp.numGlyphs = 1;

        font.glyf.headers.resize(1);
        font.glyf.hasData.resize(1);
        font.glyf.simpleGlyphs.resize(1);
        font.glyf.compositeGlyphs.resize(1);
        font.glyf.resolveStates.resize(1);

        font.hmtx.metrics.resize(1);

        font.glyf.hasData[0] = 1;

        font.glyf.resolveStates[0] =
            GlyphResolveState::Resolved;

        GlyphHeader& header = font.glyf.headers[0];

        header.numContours = 1;
        header.xMin = 0;
        header.yMin = 0;
        header.xMax = 1024;
        header.yMax = 1024;

        font.hmtx.metrics[0].advanceWidth = 1280;
        font.hmtx.metrics[0].leftSideBearing = 0;

        GlyphOutline& outline =
            font.glyf.simpleGlyphs[0].outline;

        outline.points.clear();
        outline.segments.clear();
        outline.contours.clear();

        const GlyphOutlinePoint points[] = {
            { 0.0f,    0.0f },
            { 0.0f,    1024.0f },
            { 1024.0f, 1024.0f },
            { 1024.0f, 0.0f }
        };

        for(u32 i = 0; i < 4; ++i) {
            outline.points.push_back(points[i]);

            GlyphSegment segment = {};

            segment.type = GlyphSegmentType::Line;
            segment.start = points[i];
            segment.end = points[(i + 1) % 4];

            outline.segments.push_back(segment);
        }

        GlyphContour contour = {};

        contour.firstSegment = 0;
        contour.segmentCount = 4;

        outline.contours.push_back(contour);
    }

    static bool TestValidSyntheticGlyph() {
        ParsedFont font = {};

        InitializeSyntheticGlyph(font);

        const FontRasterDesc desc = {};

        FontGlyphBitmap bitmap;

        if(!FontRasterizer_Rasterize(
            font, 0, desc, &bitmap)) {
            return false;
        }

        if(bitmap.glyphIndex != 0 ||
            bitmap.width != 16 ||
            bitmap.height != 16 ||
            bitmap.bearingX != 0 ||
            bitmap.bearingY != 16 ||
            bitmap.advanceX != 20.0f ||
            bitmap.pixels.size() != 256) {
            return false;
        }

        // Every pixel should be completely covered.
        for(u64 i = 0; i < bitmap.pixels.size(); ++i) {
            if(bitmap.pixels[i] != 255)
                return false;
        }

        return true;
    }

    static bool TestInvalidOutlineSegments() {
        ParsedFont font = {};

        InitializeSyntheticGlyph(font);

        const FontRasterDesc desc = {};

        GlyphOutline& outline =
            font.glyf.simpleGlyphs[0].outline;

        const f32 nan =
            std::numeric_limits<f32>::quiet_NaN();

        const f32 infinity =
            std::numeric_limits<f32>::infinity();

        // NaN starting coordinate.
        outline.segments[0].start.x = nan;

        if(!ExpectRasterizationFailure(font, 0, desc))
            return false;

        // Infinite ending coordinate.
        InitializeSyntheticGlyph(font);

        outline.segments[0].end.y = infinity;

        if(!ExpectRasterizationFailure(font, 0, desc))
            return false;

        // Negative infinite coordinate.
        InitializeSyntheticGlyph(font);

        outline.segments[0].start.y = -infinity;

        if(!ExpectRasterizationFailure(font, 0, desc))
            return false;

        // Invalid quadratic control point.
        InitializeSyntheticGlyph(font);

        outline.segments[0].type =
            GlyphSegmentType::Quadratic;

        outline.segments[0].control.x = nan;

        if(!ExpectRasterizationFailure(font, 0, desc))
            return false;

        // Unsupported segment type.
        InitializeSyntheticGlyph(font);

        outline.segments[0].type =
            static_cast<GlyphSegmentType>(255);

        if(!ExpectRasterizationFailure(font, 0, desc))
            return false;

        // Disconnected adjacent segments.
        InitializeSyntheticGlyph(font);

        outline.segments[1].start.x += 1.0f;

        if(!ExpectRasterizationFailure(font, 0, desc))
            return false;

        // Unclosed contour.
        InitializeSyntheticGlyph(font);

        outline.segments[3].end.x += 1.0f;

        if(!ExpectRasterizationFailure(font, 0, desc))
            return false;

        return true;
    }

    static bool TestInvalidOutlineContours() {
        ParsedFont font = {};

        InitializeSyntheticGlyph(font);

        const FontRasterDesc desc = {};

        GlyphOutline& outline =
            font.glyf.simpleGlyphs[0].outline;

        // Segments without any contours.
        outline.contours.clear();

        if(!ExpectRasterizationFailure(font, 0, desc))
            return false;

        // Starting index outside the segment array.
        InitializeSyntheticGlyph(font);

        outline.contours[0].firstSegment = 5;

        if(!ExpectRasterizationFailure(font, 0, desc))
            return false;

        // Excessive segment count.
        InitializeSyntheticGlyph(font);

        outline.contours[0].segmentCount = 5;

        if(!ExpectRasterizationFailure(font, 0, desc))
            return false;

        // Maximum possible segment count.
        InitializeSyntheticGlyph(font);

        outline.contours[0].segmentCount =
            std::numeric_limits<u32>::max();

        if(!ExpectRasterizationFailure(font, 0, desc))
            return false;

        // Unclaimed leading segment.
        InitializeSyntheticGlyph(font);

        outline.contours[0].firstSegment = 1;
        outline.contours[0].segmentCount = 3;

        if(!ExpectRasterizationFailure(font, 0, desc))
            return false;

        // Overlapping contour ranges.
        InitializeSyntheticGlyph(font);

        outline.contours.push_back({ 2, 2 });

        if(!ExpectRasterizationFailure(font, 0, desc))
            return false;

        // Unclaimed trailing segment.
        InitializeSyntheticGlyph(font);

        GlyphSegment extraSegment = {};

        outline.segments.push_back(extraSegment);

        if(!ExpectRasterizationFailure(font, 0, desc))
            return false;

        // Nonempty contour referencing an empty segment array.
        InitializeSyntheticGlyph(font);

        outline.segments.clear();

        if(!ExpectRasterizationFailure(font, 0, desc))
            return false;

        // Empty contour with an invalid starting index.
        InitializeSyntheticGlyph(font);

        outline.contours.push_back({ 5, 0 });

        if(!ExpectRasterizationFailure(font, 0, desc))
            return false;

        return true;
    }

    static bool TestValidDegenerateOutlines() {
        ParsedFont font = {};

        InitializeSyntheticGlyph(font);

        const FontRasterDesc desc = {};

        GlyphOutline& outline =
            font.glyf.simpleGlyphs[0].outline;

        FontGlyphBitmap bitmap;

        // Completely empty resolved outline.
        outline.segments.clear();
        outline.contours.clear();
        outline.points.clear();

        font.glyf.headers[0].numContours = 0;

        if(!FontRasterizer_Rasterize(
            font, 0, desc, &bitmap)) {
            return false;
        }

        if(bitmap.width != 0 ||
            bitmap.height != 0 ||
            bitmap.pixels.size() != 0 ||
            bitmap.advanceX != 20.0f) {
            return false;
        }

        // Single-point contour with no segments.
        outline.points.push_back({ 0.0f, 0.0f });
        outline.contours.push_back({ 0, 0 });

        font.glyf.headers[0].numContours = 1;

        if(!FontRasterizer_Rasterize(
            font, 0, desc, &bitmap)) {
            return false;
        }

        if(bitmap.width != 0 ||
            bitmap.height != 0 ||
            bitmap.pixels.size() != 0 ||
            bitmap.advanceX != 20.0f) {
            return false;
        }

        // Valid drawable contour followed by an empty contour.
        InitializeSyntheticGlyph(font);

        outline.contours.push_back({ 4, 0 });

        font.glyf.headers[0].numContours = 2;

        if(!FontRasterizer_Rasterize(
            font, 0, desc, &bitmap)) {
            return false;
        }

        if(bitmap.width != 16 ||
            bitmap.height != 16 ||
            bitmap.pixels.size() != 256) {
            return false;
        }

        for(u64 i = 0; i < bitmap.pixels.size(); ++i) {
            if(bitmap.pixels[i] != 255)
                return false;
        }

        return true;
    }

    static bool RunOutlineValidationTests() {
        const bool validGlyph =
            TestValidSyntheticGlyph();

        const bool invalidSegments =
            TestInvalidOutlineSegments();

        const bool invalidContours =
            TestInvalidOutlineContours();

        const bool degenerateOutlines =
            TestValidDegenerateOutlines();

        printf("[%s] Valid synthetic glyph\n",
            validGlyph ? "PASS" : "FAIL");

        printf("[%s] Invalid outline segments\n",
            invalidSegments ? "PASS" : "FAIL");

        printf("[%s] Invalid outline contours\n",
            invalidContours ? "PASS" : "FAIL");

        printf("[%s] Valid degenerate outlines\n",
            degenerateOutlines ? "PASS" : "FAIL");

        return validGlyph &&
            invalidSegments &&
            invalidContours &&
            degenerateOutlines;
    }

    ///////////////////////////////////////////////////

	bool FontBuilder_Build(const ParsedFont& font, const FontBuildDesc& desc, FontAsset* outAsset) {
        if(outAsset == nullptr)
            return false;

        // Stage 1: Unicode glyph selection.
        FontGlyphSelectionResult selection = {};

        if(!FontGlyphSelection_Build(font, desc, &selection)) {
            return false;
        }

        std::printf("\nFont Glyph Selection\n");
        std::printf("--------------------\n");

        std::printf(
            "Unicode mappings: %llu\n",
            static_cast<unsigned long long>(selection.mappings.size()));

        std::printf(
            "Unique glyphs:    %llu\n",
            static_cast<unsigned long long>(selection.glyphIndices.size()));

       

        // Temporary rasterizer diagnostic.


        u32 validationGlyphIndex = 0;

        if(!CmapTable_FindGlyph(
            font.cmap,
            0x0041,
            &validationGlyphIndex)) {
            return false;
        }

        if(!FontRasterizer_RunValidationTests(
            font,
            validationGlyphIndex)) {
            printf("[FAIL] Rasterizer API validation tests\n");
            return false;
        }

        printf("[PASS] Rasterizer API validation tests\n");

        if(!RunOutlineValidationTests())
            return false;

        if(!RunRasterizerDiagnostics(font))
            return false;

        // Stage 3: Atlas packing.
        // TODO

        // Stage 4: FontAsset construction.
        // TODO

        return true; // Full asset build not implemented yet.
	}

}