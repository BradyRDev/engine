#ifndef FONT_LOCA_TABLE_H_
#define FONT_LOCA_TABLE_H_

#include <font_file.h>
#include <font_types.h>
#include <core/array.h>

namespace Font {

	struct LocaTable {
		Container::Array<u32> offsets;
	};

	bool LocaTable_Parse(const FontFile& file, const TableRecord& record, u16 numGlyphs, i16 indexToLocFormat, LocaTable* outTable);

	bool LocaTable_GetGlyphRange(const LocaTable& table, u32 glyphIndex, u32* outOffset, u32* outLength);
}

#endif