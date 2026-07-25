#include "font_parser.h"

#include <cstdio>

namespace WM {

    inline uint16_t ReadBigEndian16(const uint8_t* p) {
        return(uint16_t(p[0]) << 8) | uint16_t(p[1]);
    }

    inline uint32_t ReadBigEndian32(const uint8_t* p) {
        return(uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
    }

    inline uint32_t Font_MakeTag(char a, char b, char c, char d) {
        return (uint32_t(uint8_t(a)) << 24) | (uint32_t(uint8_t(b)) << 16) | (uint32_t(uint8_t(c)) << 8) | uint32_t(uint8_t(d));
    }

    static FontType FontParser_DetectType(uint32_t scalerType) {
        if(scalerType == 0x00010000)
            return FontType::TrueType;

        if(scalerType == Font_MakeTag('O', 'T', 'T', 'O'))
            return FontType::OpenType;

        if(scalerType == Font_MakeTag('t', 'r', 'u', 'e'))
            return FontType::AppleTrueType;

        if(scalerType == Font_MakeTag('t', 'y', 'p', '1'))
            return FontType::Type1;

        return FontType::Unknown;
    }

    static bool FontParser_ValidateTableBounds(const FontFile& file, const FontTableRecord& table) {
        const uint64_t offset = table.offset;
        const uint64_t length = table.length;

        if(offset > file.size)
            return false;

        if(length > file.size - offset)
            return false;

        return true;
    }

    const char* FontType_ToString(FontType type) {
        switch(type) {
            case FontType::TrueType:      return "TrueType";
            case FontType::OpenType:   return "OpenType/CFF";
            case FontType::AppleTrueType: return "Apple TrueType";
            case FontType::Type1:         return "Type1";
            default:                      return "Unknown";
        }
    }

    void FontTag_ToString(uint32_t tag, char outTag[5]) {
        if(!outTag)
            return;

        outTag[0] = char((tag >> 24) & 0xFF);
        outTag[1] = char((tag >> 16) & 0xFF);
        outTag[2] = char((tag >> 8) & 0xFF);
        outTag[3] = char(tag & 0xFF);
        outTag[4] = '\0';
    }

    const FontTableRecord* FontParser_FindTable(const FontParseResult& result, uint32_t tag) {
        for(uint32_t i = 0; i < result.tableCount; ++i) {
            if(result.tables[i].tag == tag)
                return &result.tables[i];
        }

        return nullptr;
    }

    bool FontParser_Parse(const FontFile& file, FontParseResult* outResult) {
        if(!file.data || file.size < 12) {
            std::printf("Font parser error: file too small for sfnt header.\n");
            return false;
        }

        if(!outResult) {
            std::printf("Font parser error: output result is null.\n");
            return false;
        }

        *outResult = {};

        const uint8_t* data = file.data;

        FontOffsetTable table = {};
        table.scalerType = ReadBigEndian32(data + 0);
        table.numTables = ReadBigEndian16(data + 4);
        table.searchRange = ReadBigEndian16(data + 6);
        table.entrySelector = ReadBigEndian16(data + 8);
        table.rangeShift = ReadBigEndian16(data + 10);

        FontType type = FontParser_DetectType(table.scalerType);

        if(type == FontType::Unknown) {
            std::printf("Font parser error: unknown sfnt scaler type: 0x%08X\n", table.scalerType);
            return false;
        }

        if(table.numTables == 0) {
            std::printf("Font parser error: font has zero tables.\n");
            return false;
        }

        if(table.numTables > kMaxTables) {
            std::printf("Font parser error: table count %u exceeds supported maximum %u.\n", table.numTables, kMaxTables);
            return false;
        }

        uint64_t tableDirectorySize = 12ull + uint64_t(table.numTables) * 16ull;

        if(tableDirectorySize > file.size) {
            std::printf("Font parser error: table directory extends beyond file size.\n");
            return false;
        }

        outResult->type = type;
        outResult->offsetTable = table;
        outResult->tableCount = table.numTables;

        for(uint32_t i = 0; i < outResult->tableCount; ++i) {
            const uint64_t recordOffset = 12ull + uint64_t(i) * 16ull;
            const uint8_t* recordData = data + recordOffset;

            FontTableRecord record = {};
            record.tag = ReadBigEndian32(recordData + 0);
            record.checksum = ReadBigEndian32(recordData + 4);
            record.offset = ReadBigEndian32(recordData + 8);
            record.length = ReadBigEndian32(recordData + 12);

            if(!FontParser_ValidateTableBounds(file, record)) {
                char tagString[5] = {};
                FontTag_ToString(record.tag, tagString);

                std::printf(
                    "Font parser error: table '%s' is outside the font file. Offset=%u Length=%u FileSize=%llu\n",
                    tagString,
                    record.offset,
                    record.length,
                    static_cast<unsigned long long>(file.size));

                *outResult = {};
                return false;
            }

            outResult->tables[i] = record;
        }

        return true;
    }

}