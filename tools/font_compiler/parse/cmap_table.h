#ifndef FONT_CMAP_TABLE_H_
#define FONT_CMAP_TABLE_H_

#include <font_parser.h>
#include <font_types.h>

namespace Font {

	bool CmapTable_Parse(const FontFile& file, ParseResult* result);

	bool CmapTable_FindGlyph(const CmapTable& table, u32 codePoint, u32* outGlyphIndex);
}

#endif