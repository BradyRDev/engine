#ifndef FONT_VHEA_TABLE_H_
#define FONT_VHEA_TABLE_H_

#include <font_file.h>
#include <font_types.h>

namespace Font {

    bool VheaTable_Parse(const FontFile& file, ParseResult* result);

}

#endif	