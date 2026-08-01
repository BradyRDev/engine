#ifndef FONT_LOCA_TABLE_H_
#define FONT_LOCA_TABLE_H_

#include <core/types.h>
#include "font_types.h"
#include "font_file.h"

namespace Font {

	bool LocaTable_Parse(const FontFile& file, ParseResult* result);

	bool LocaTable_GetGlyphRange(
		const LocaTable& table,
		u32 glyphIndex,
		u32* outOffset,
		u32* outLength
	);
}

#endif