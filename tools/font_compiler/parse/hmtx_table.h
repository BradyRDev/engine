#ifndef FONT_HMTX_TABLE_H_
#define FONT_HMTX_TABLE_H_

#include <font_file.h>
#include <font_types.h>

namespace Font {

	bool HmtxTable_Parse(const FontFile& file, ParseResult* result);

	bool HmtxTable_GetMetric(const HmtxTable& table, u32 glyphIndex, const HorizontalMetric** outMetric);
}

#endif