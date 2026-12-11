#include "font_glyph_selection.h"

#include <cstdio>
#include <utility>
#include <core/algorithm.h>

namespace Font {

    static bool IsValidUnicodeScalar(u32 codePoint) {
        return codePoint <= 0x10FFFFu && !(codePoint >= 0xD800u && codePoint <= 0xDFFFu);
    }

    static bool AddGlyph(u32 glyphIndex, u32 numGlyphs, FontGlyphSelectionResult* result) {
        if(glyphIndex >= numGlyphs) {
            return false;
        }

        result->glyphIndices.push_back(glyphIndex);
        return true;
    }

    static bool AddMapping(u32 codePoint, u32 glyphIndex, u32 numGlyphs, FontGlyphSelectionResult* result) {
        if(!IsValidUnicodeScalar(codePoint)) {
            return false;
        }

        if(!AddGlyph(glyphIndex, numGlyphs, result)) {
            return false;
        }

        FontGlyphMapping mapping = {};
        mapping.codePoint = codePoint;
        mapping.glyphIndex = glyphIndex;

        result->mappings.push_back(mapping);
        return true;
    }

    static bool AddCodePoint(const ParsedFont& font, u32 codePoint, FontGlyphSelectionResult* result) {
        if(!IsValidUnicodeScalar(codePoint)) {
            return false;
        }

        u32 glyphIndex = 0;

        if(!CmapTable_FindGlyph(font.cmap, codePoint, &glyphIndex)) {
            // Not every font supports every Unicode character.
            return true;
        }

        return AddMapping(codePoint, glyphIndex, font.maxp.numGlyphs, result);
    }

	bool FontGlyphSelection_Build(const ParsedFont& font, const FontBuildDesc& desc, FontGlyphSelectionResult* outResult) {
        if(outResult == nullptr) {
            return false;
        }

        FontGlyphSelectionResult result = {};

        const u32 numGlyphs = font.maxp.numGlyphs;

        if(numGlyphs == 0) {
            std::printf("Font glyph selection error: font contains no glyphs.\n");
            return false;
        }

        // Glyph 0 is the conventional .notdef fallback.
        if(!AddGlyph(0, numGlyphs, &result)) {
            return false;
        }

        switch(desc.glyphSelection) {

            case FontGlyphSelection::Explicit:
            {

                for(u32 i = 0; i < desc.ranges.size(); ++i) {
                    const UnicodeRange& range = desc.ranges[i];

                    if(range.first > range.last || !IsValidUnicodeScalar(range.first) || !IsValidUnicodeScalar(range.last)) {
                        std::printf("Font glyph selection error: invalid Unicode range.\n");
                        return false;
                    }

                    for(u32 cp = range.first; cp <= range.last; ++cp) {
                        if(!IsValidUnicodeScalar(cp)) {
                            continue;
                        }

                        if(!AddCodePoint(font, cp, &result)) {
                            return false;
                        }
                    }
                }

                for(u32 i = 0; i < desc.codePoints.size(); ++i) {
                    if(!AddCodePoint(font, desc.codePoints[i], &result)) {
                        return false;
                    }
                }

                break;
            }

            case FontGlyphSelection::AllMapped:
            {

                for(u32 i = 0; i < font.cmap.mappings.size(); ++i) {
                    const CmapMapping& mapping = font.cmap.mappings[i];

                    if(!AddMapping(mapping.codePoint, mapping.glyphIndex, numGlyphs, &result)) {
                        return false;
                    }
                }

                break;
            }

            case FontGlyphSelection::AllGlyphs:
            {

                // Retain the Unicode mappings as well.
                for(u32 i = 0; i < font.cmap.mappings.size(); ++i) {
                    const CmapMapping& mapping = font.cmap.mappings[i];

                    if(!AddMapping(mapping.codePoint, mapping.glyphIndex, numGlyphs, &result)) {
                        return false;
                    }
                }

                for(u32 glyphIndex = 0; glyphIndex < numGlyphs; ++glyphIndex) {
                    if(!AddGlyph(glyphIndex, numGlyphs, &result)) {
                        return false;
                    }
                }

                break;
            }

            default:
                std::printf(
                    "Font glyph selection error: unsupported selection mode.\n");
                return false;
        }

        // Sort glyph IDs.
        Algorithm::IntroSort(result.glyphIndices.data(), result.glyphIndices.size());

        // Deduplicate sorted glyph IDs.
        {
            u64 writeIndex = 0;

            for(u64 readIndex = 0; readIndex < result.glyphIndices.size(); ++readIndex) {
                if(writeIndex == 0 || result.glyphIndices[readIndex] != result.glyphIndices[writeIndex - 1]) {
                    result.glyphIndices[writeIndex++] = result.glyphIndices[readIndex];
                }
            }

            result.glyphIndices.resize(writeIndex);
        }

        // Sort Unicode mappings.
        Algorithm::IntroSort(result.mappings.data(), result.mappings.size());

        for(u64 i = 1; i < result.mappings.size(); ++i) {
            const FontGlyphMapping& previous = result.mappings[i - 1];
            const FontGlyphMapping& current = result.mappings[i];

            if(previous.codePoint == current.codePoint &&
                previous.glyphIndex != current.glyphIndex) {
                std::printf("Font glyph selection error: conflicting mappings for Unicode U+%04X.\n", current.codePoint);
                return false;
            }
        }

        // Deduplicate mappings by code point.
        {
            u64 writeIndex = 0;

            for(u64 readIndex = 0; readIndex < result.mappings.size(); ++readIndex) {
                if(writeIndex == 0 || result.mappings[readIndex].codePoint != result.mappings[writeIndex - 1].codePoint) {
                    result.mappings[writeIndex++] = result.mappings[readIndex];
                }
            }

            result.mappings.resize(writeIndex);
        }

        *outResult = std::move(result);
        return true;
	}

}