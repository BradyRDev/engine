#ifndef FONT_MAXP_TABLE_H_
#define FONT_MAXP_TABLE_H_

#include "font_file.h"
#include "font_types.h"

namespace Font {

    bool MaxpTable_Parse(const FontFile& file, ParseResult* result);

    const char* MaxpVersion_ToString(MaxpVersion version);
}

#endif