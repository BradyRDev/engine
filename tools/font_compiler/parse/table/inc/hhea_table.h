#ifndef FONT_HHEA_TABLE_H_
#define FONT_HHEA_TABLE_H_

#include <font_types.h>
#include <font_file.h>

namespace Font {

	bool HheaTable_Parse(const FontFile& file, ParseResult* result);
}

#endif	