#ifndef FONT_ASSET_H_
#define FONT_ASSET_H_

#include <core/types.h>
#include <core/array.h>

namespace Font {

    enum class FontAtlasFormat : u8 {
        R8_UNORM
    };

    struct FontGlyphMapping {
        u32 codePoint = 0;
        u32 glyphIndex = 0;

        bool operator<(const FontGlyphMapping& other) const {
            if(codePoint != other.codePoint)
                return codePoint < other.codePoint;

            return glyphIndex < other.glyphIndex;
        }
    };

    struct FontGlyphMetrics {
        // Original glyph ID from the source font.
        u32 glyphIndex = 0;

        // Horizontal layout metrics, in pixels.
        f32 advanceX = 0.0f;
        f32 bearingX = 0.0f;

        // Bitmap position relative to the baseline, in pixels.
        f32 bearingY = 0.0f;

        // Bitmap dimensions.
        u32 width = 0;
        u32 height = 0;

        // Atlas page and pixel-space rectangle.
        u32 atlasPage = 0;
        u32 atlasX = 0;
        u32 atlasY = 0;

        // False for glyphs without visible bitmap data.
        bool hasBitmap = false;
    };

    struct FontAtlasPage {
        u32 width = 0;
        u32 height = 0;

        FontAtlasFormat format = FontAtlasFormat::R8_UNORM;

        // One byte per pixel for R8_UNORM.
        Container::Array<u8> pixels;
    };

    struct FontAsset {
        // Requested size used to generate the atlas.
        u32 pixelSize = 0;

        // Font-wide metrics, scaled to pixels.
        f32 ascender = 0.0f;
        f32 descender = 0.0f;
        f32 lineGap = 0.0f;

        // Original font coordinate scale.
        u16 unitsPerEm = 0;

        // Unicode code point -> source glyph ID.
        Container::Array<FontGlyphMapping> mappings;

        // Glyph records, indexed logically by glyph ID.
        Container::Array<FontGlyphMetrics> glyphs;

        // One or more atlas pages.
        Container::Array<FontAtlasPage> atlasPages;
    };

}

#endif