#ifndef WM_FONT_PARSER_H_
#define WM_FONT_PARSER_H_

#include <cstdint>
#include "font_file.h"

namespace WM {

    constexpr uint32_t kMaxTables = 256;

    enum class FontType {
        Unknown,
        TrueType,
        OpenType,
        AppleTrueType,
        Type1
    };

    struct FontOffsetTable {
        uint32_t scalerType;

        uint16_t numTables;
        uint16_t searchRange;
        uint16_t entrySelector;
        uint16_t rangeShift;
    };

    struct FontTableRecord {
        uint32_t tag;
        uint32_t checksum;
        uint32_t offset;
        uint32_t length;
    };

    

    struct FontParseResult {
        FontType type = FontType::Unknown;
        FontOffsetTable offsetTable = {};

        FontTableRecord tables[kMaxTables] = {};
        uint32_t tableCount = 0;
    };

    bool FontParser_Parse(const FontFile& file, FontParseResult* outResult);

    const FontTableRecord* FontParser_FindTable(const FontParseResult& result, uint32_t tag);

    const char* FontType_ToString(FontType type);

    void FontTag_ToString(uint32_t tag, char outTag[5]);
}

#endif // !WM_FONT_PARSER_H_