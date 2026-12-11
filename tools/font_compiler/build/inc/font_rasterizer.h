#ifndef FONT_RASTERIZER_H_
#define FONT_RASTERIZER_H_

#include <core/types.h>
#include <core/array.h>

#include <font_parser.h>

namespace Font {

    struct FontRasterDesc {
        // Pixels per em.
        u32 pixelSize = 32;

        // Number of coverage samples per pixel axis.
        // 4 = 16 samples per pixel.
        u32 supersampling = 4;

        // Maximum permitted deviation in pixel coordinates.
        f32 curveTolerance = 0.25f;
    };

    struct FontGlyphBitmap {
        u32 glyphIndex = 0;

        u32 width = 0;
        u32 height = 0;

        // Pixel-space position relative to the baseline.
        i32 bearingX = 0;
        i32 bearingY = 0;

        // Horizontal advance in pixels.
        f32 advanceX = 0.0f;

        // Top-to-bottom, one byte per pixel.
        Container::Array<u8> pixels;
    };

    bool FontRasterizer_Rasterize(const ParsedFont& font, u32 glyphIndex, const FontRasterDesc& desc, FontGlyphBitmap* outBitmap);

}

#endif