#ifndef FONT_BUILDER_H_
#define FONT_BUILDER_H_

#include <core/types.h>
#include <core/array.h>

#include <font_parser.h>
#include "font_asset.h"


namespace Font {

	struct UnicodeRange {
		u32 first = 0;
		u32 last = 0;
	};

	enum class FontGlyphSelection : u8 {
		Explicit,
		AllMapped,
		AllGlyphs
	};

	enum class FontRasterMode : u8 {
		Grayscale
	};

	struct FontBuildDesc {

		// Requested font size in pixels.
		u32 pixelSize = 32;

		// Unicode selection.
		FontGlyphSelection glyphSelection =	FontGlyphSelection::Explicit;

		Container::Array<UnicodeRange> ranges;
		Container::Array<u32> codePoints;

		u32 atlasWidth = 512;
		u32 atlasHeight = 512;
		u32 glyphPadding = 2;

		FontRasterMode rasterMode = FontRasterMode::Grayscale;
	};

	struct FontAsset;

	bool FontBuilder_Build(const ParsedFont& font, const FontBuildDesc& desc, FontAsset* outAsset);

}

#endif