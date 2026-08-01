#ifndef FONT_HEAD_TABLE_H_
#define FONT_HEAD_TABLE_H_

#include <font_file.h>
#include <font_types.h>

namespace Font {

    bool HeadTable_Parse(const FontFile& file, ParseResult* result);
}

#endif