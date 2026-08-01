#ifndef FONT_PARSER_H_
#define FONT_PARSER_H_

#include <font_file.h>
#include <font_types.h>

namespace Font {

    bool FontParser_Parse(const FontFile& file, ParseResult* outResult);

    const char* FontType_ToString(FontType type);

    void FontTag_ToString(uint32_t tag, char outTag[5]);
}

#endif