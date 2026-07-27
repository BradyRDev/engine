#include "font_parser.h"
#include "font_endian.h"

#include <cstdio>

namespace WM {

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

    static bool FontParser_FindRequiredTable(const FontParseResult& result, uint32_t tag, FontTableRecord* outRecord) {
        if(!outRecord) {
            std::printf("Font parser error: output table record is null.\n");
            return false;
        }

        const FontTableRecord* record = FontParser_FindTable(result, tag);

        if(!record) {
            char tagString[5] = {};
            FontTag_ToString(tag, tagString);

            std::printf(
                "Font parser error: required '%s' table is missing.\n",
                tagString);

            return false;
        }

        *outRecord = *record;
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

        FontParseResult result = {};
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

        result.type = type;
        result.offsetTable = table;
        result.tableCount = table.numTables;

        for(uint32_t i = 0; i < result.tableCount; ++i) {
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

                return false;
            }

            result.tables[i] = record;
        }

        if(!FontParser_FindRequiredTable(result, Font_MakeTag('h', 'e', 'a', 'd'), &result.headRecord) ||
            !FontParser_FindRequiredTable(result, Font_MakeTag('m', 'a', 'x', 'p'), &result.maxpRecord) ||
            !FontParser_FindRequiredTable(result, Font_MakeTag('l', 'o', 'c', 'a'), &result.locaRecord) ||
            !FontParser_FindRequiredTable(result, Font_MakeTag('g', 'l', 'y', 'f'), &result.glyfRecord)) {
            return false;
        }

        if(!FontHeadTable_Parse(file, result.headRecord, &result.head)) {
            return false;
        }

        if(!FontMaxpTable_Parse(file, result.maxpRecord, &result.maxp)) {
            return false;
        }

        const uint64_t locaEntryCount = uint64_t(result.maxp.numGlyphs) + 1ull;
        const uint64_t locaEntrySize = result.head.indexToLocFormat == 0 ? 2ull : 4ull;
        const uint64_t expectedLocaSize = locaEntryCount * locaEntrySize;

        if(result.locaRecord.length < expectedLocaSize) {
            std::printf(
                "Font parser error: 'loca' table is too small. Expected at least %llu bytes, found %u.\n",
                static_cast<unsigned long long>(expectedLocaSize),
                result.locaRecord.length);

            return false;
        }

        *outResult = result;
        return true;
    }

}