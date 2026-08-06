#ifndef FONT_GLYF_TABLE_H_
#define FONT_GLYF_TABLE_H_

#include "font_types.h"
#include "font_file.h"

#include <core/types.h>

namespace Font {

	bool GlyfTable_Parse(const FontFile& file, ParseResult* result);

	bool GlyfTable_GetGlyphHeader(const GlyfTable& table, u32 glyphIndex, const GlyphHeader** outHeader);

	bool GlyfTable_GetSimpleGlyph(const GlyfTable& table, u32 glyphIndex, const SimpleGlyph** outGlyph);

	bool GlyfTable_GetCompositeGlyph(const GlyfTable& table, u32 glyphIndex, const CompositeGlyph** outGlyph);

	bool GlyfTable_GetResolvedOutline(const GlyfTable& table, u32 glyphIndex, const GlyphOutline** outOutline);
}

#endif