#ifndef WM_FONT_PARSER_H_
#define WM_FONT_PARSER_H_

#include "font_file.h"
#include "font_types.h"
#include "head_table.h"
#include "maxp_table.h"
#include "loca_table.h"

#include <cstdint>

namespace Font {

    struct FontParseResult {
        FontType type = FontType::Unknown;
        FontOffsetTable offsetTable = {};

        FontTableRecord tables[kMaxTables] = {};
        uint32_t tableCount = 0;

        FontHeadTable head = {};
        FontMaxpTable maxp = {};
        FontLocaTable loca = {};

        FontTableRecord headRecord = {};
        FontTableRecord maxpRecord = {};
        FontTableRecord locaRecord = {};
        FontTableRecord cmapRecord = {};
        FontTableRecord hheaRecord = {};
        FontTableRecord hmtxRecord = {};
        FontTableRecord glyfRecord = {};
    };

    bool FontParser_Parse(const FontFile& file, FontParseResult* outResult);

    const FontTableRecord* FontParser_FindTable(const FontParseResult& result, uint32_t tag);

    const char* FontType_ToString(FontType type);

    void FontTag_ToString(uint32_t tag, char outTag[5]);
}

#endif // !WM_FONT_PARSER_H_