#ifndef FONT_GLYPH_SELECTION_H_
#define FONT_GLYPH_SELECTION_H_

#include <core/types.h>
#include <core/array.h>

#include <font_builder.h>
#include <font_asset.h>

namespace Font {

    struct FontGlyphSelectionResult {
        // Sorted by code point.
        Container::Array<FontGlyphMapping> mappings;

        // Unique glyph IDs, sorted ascending.
        Container::Array<u32> glyphIndices;
    };

    bool FontGlyphSelection_Build(const ParsedFont& font, const FontBuildDesc& desc, FontGlyphSelectionResult* outResult);

}

#endif