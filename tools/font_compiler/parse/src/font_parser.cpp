#include "font_parser.h"
#include "font_endian.h"

#include <core/types.h>

#include "head_table.h"
#include "maxp_table.h"
#include "cmap_table.h"
#include "hhea_table.h"
#include "hmtx_table.h"
#include "vhea_table.h"
#include "vmtx_table.h"
#include "loca_table.h"
#include "glyf_table.h"

#include <cstdio>
#include <utility>

namespace Font {

    static FontType FontParser_DetectType(u32 scalerType) {
        if(scalerType == 0x00010000)
            return FontType::TrueType;

        if(scalerType == MakeTag('O', 'T', 'T', 'O'))
            return FontType::OpenType;

        if(scalerType == MakeTag('t', 'r', 'u', 'e'))
            return FontType::AppleTrueType;

        if(scalerType == MakeTag('t', 'y', 'p', '1'))
            return FontType::Type1;

        return FontType::Unknown;
    }

    static bool FontParser_ValidateTableBounds(const FontFile& file, const TableRecord& table) {
        const u64 offset = table.offset;
        const u64 length = table.length;

        if(offset > file.size)
            return false;

        if(length > file.size - offset)
            return false;

        return true;
    }

    const char* FontType_ToString(FontType type) {
        switch(type) {
            case FontType::TrueType:      return "TrueType";
            case FontType::OpenType:      return "OpenType/CFF";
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

    bool FontParser_Parse(const FontFile& file, ParseResult* outResult) {
        if(!file.data || file.size < 12) {
            std::printf("Font parser error: file too small for sfnt header.\n");
            return false;
        }

        if(!outResult) {
            std::printf("Font parser error: output result is null.\n");
            return false;
        }

        ParseResult result = {};
        const u8* data = file.data;

        OffsetTable offsetTable = {};
        offsetTable.scalerType = ReadBigEndian32(data + 0);
        offsetTable.numTables = ReadBigEndian16(data + 4);
        offsetTable.searchRange = ReadBigEndian16(data + 6);
        offsetTable.entrySelector = ReadBigEndian16(data + 8);
        offsetTable.rangeShift = ReadBigEndian16(data + 10);

        FontType type = FontParser_DetectType(offsetTable.scalerType);

        if(type == FontType::Unknown) {
            std::printf("Font parser error: unknown sfnt scaler type: 0x%08X\n", offsetTable.scalerType);
            return false;
        }

        if(offsetTable.numTables == 0) {
            std::printf("Font parser error: font has zero tables.\n");
            return false;
        }

        if(offsetTable.numTables > kMaxTables) {
            std::printf("Font parser error: table count %u exceeds supported maximum %u.\n", offsetTable.numTables, kMaxTables);
            return false;
        }

        u64 tableDirectorySize = 12ull + u64(offsetTable.numTables) * 16ull;

        if(tableDirectorySize > file.size) {
            std::printf("Font parser error: table directory extends beyond file size.\n");
            return false;
        }

        result.type = type;
        result.offsetTable = offsetTable;
        result.tableCount = offsetTable.numTables;

        for(u32 i = 0; i < result.tableCount; ++i) {
            const u64 recordOffset = 12ull + u64(i) * 16ull;
            const u8* recordData = data + recordOffset;

            TableRecord record = {};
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

        if(!HeadTable_Parse(file, &result)) {
            return false;
        }

        if(!MaxpTable_Parse(file, &result)) {
            return false;
        }

        if(!CmapTable_Parse(file, &result)) {
            return false;
        }

        if(!HheaTable_Parse(file, &result)) {
            return false;
        }

        if(!HmtxTable_Parse(file, &result)) {
            return false;
        }

        if(!VheaTable_Parse(file, &result)) {
            return false;
        }

        if(!VmtxTable_Parse(file, &result)) {
            return false;
        }

        if(!LocaTable_Parse(file, &result)) {
            return false;
        }

        if(!GlyfTable_Parse(file, &result)) {
            return false;
        }

        *outResult = std::move(result);
        return true;
    }

}