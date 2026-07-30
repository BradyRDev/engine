#ifndef FONT_COMPILER_LOCA_TABLE_H_
#define FONT_COMPILER_LOCA_TABLE_H_

#include <core/array.h>
#include <core/types.h>

#include "font_types.h"

namespace Font {

	struct FontLocaTable {
		// Normalized byte offsets relative to the beginning of the glyf table.
		//
		// Entry i is the beginning of glyph i.
		// Entry i + 1 is the end of glyph i.
		Container::Array<u32> offsets;
	};

	bool FontLocaTable_Parse(
		const u8* fileData, 
		u64 fileSize, 
		const FontTableRecord& locaRecord,
		const FontTableRecord& glyfRecord,
		u16 indexToLoc, 
		u16 numGlyphs, 
		Memory::Allocator* allocator, 
		FontLocaTable* outTable);

	bool FontLocaTable_GetGlyphRange(
		const FontLocaTable& table,
		u32 glyphIndex,
		u32* outOffset,
		u32* outLength
	);
}

#endif