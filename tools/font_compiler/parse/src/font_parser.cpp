#include "font_parser.h"

#include <font_endian.h>
#include <core/types.h>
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

        // head table parse
        const TableRecord* headRecord = FindTableRecord(result, kTagHead);

        if(headRecord == nullptr) {
            std::printf("Font parser error: required 'head' table is missing.\n");
            return false;
        }

        if(!HeadTable_Parse(file, *headRecord, &result.font.head)) {
            return false;
        }

        // maxp table parse
        const TableRecord* maxpRecord = FindTableRecord(result, kTagMaxp);

        if(maxpRecord == nullptr) {
            std::printf("Font parser error: required 'maxp' table is missing.\n");
            return false;
        }

        if(!MaxpTable_Parse(file, *maxpRecord,&result.font.maxp)) {
            return false;
        }

        // cmap table parse
        const TableRecord* cmapRecord = FindTableRecord(result, kTagCmap);

        if(cmapRecord == nullptr) {
            std::printf("Font parser error: required 'cmap' table is missing.\n");
            return false;
        }

        if(!CmapTable_Parse(file, *cmapRecord, result.font.maxp.numGlyphs, &result.font.cmap)) {
            return false;
        }

        // hhea table parse
        const TableRecord* hheaRecord = FindTableRecord(result, kTagHhea);

        if(hheaRecord == nullptr) {
            std::printf("Font parser error: required 'hhea' table is missing.\n");
            return false;
        }

        if(!HheaTable_Parse(file, *hheaRecord, &result.font.hhea)) {
            return false;
        }

        // hmtx table parse
        const TableRecord* hmtxRecord = FindTableRecord(result, kTagHmtx);

        if(hmtxRecord == nullptr) {
            std::printf("Font parser error: required 'hmtx' table is missing.\n");
            return false;
        }

        if(!HmtxTable_Parse(file, *hmtxRecord, result.font.maxp.numGlyphs, result.font.hhea.numberOfHMetrics, &result.font.hmtx)) {
            return false;
        }

        // vhea and vmtx table parse
        const TableRecord* vheaRecord = FindTableRecord(result, kTagVhea);
        const TableRecord* vmtxRecord = FindTableRecord(result, kTagVmtx);

        if((vheaRecord == nullptr) != (vmtxRecord == nullptr)) {
            std::printf("Font parser error: 'vhea' and 'vmtx' must either both be present or both be absent.\n");
            return false;
        }

        result.font.hasVerticalMetrics = vheaRecord != nullptr;

        if(result.font.hasVerticalMetrics) {
            if(!VheaTable_Parse(file, *vheaRecord, &result.font.vhea)) {
                return false;
            }

            if(!VmtxTable_Parse(file, *vmtxRecord, result.font.maxp.numGlyphs, result.font.vhea.numberOfVMetrics, &result.font.vmtx)) {
                return false;
            }
        }

        // OS/2 table parse
        const TableRecord* os2Record = FindTableRecord(result, kTagOS2);

        if(os2Record == nullptr) {
            std::printf("Font parser error: required 'OS/2' table is missing.\n");
            return false;
        }

        if(!OS2Table_Parse(file, *os2Record, &result.font.os2)) {
            return false;
        }

        // loca table parse
        const TableRecord* locaRecord = FindTableRecord(result, kTagLoca);

        if(locaRecord == nullptr) {
            std::printf("Font parser error: required 'loca' table is missing.\n");
            return false;
        }

        if(!LocaTable_Parse(file, *locaRecord, result.font.maxp.numGlyphs, result.font.head.indexToLocFormat, &result.loca)) {
            return false;
        }

        // glyf table parse
        const TableRecord* glyfRecord = FindTableRecord(result, kTagGlyf);

        if(glyfRecord == nullptr) {
            std::printf("Font parser error: required 'glyf' table is missing.\n");
            return false;
        }

        const VmtxTable* verticalMetrics = result.font.hasVerticalMetrics ? &result.font.vmtx : nullptr;

        if(!GlyfTable_Parse(file, *glyfRecord, result.loca, result.font.maxp.numGlyphs, result.font.hmtx, verticalMetrics, &result.font.glyf)) {
            return false;
        }

        // gdef table parse
        const TableRecord* gdefRecord = FindTableRecord(result, kTagGdef);

        result.font.layout.hasGdef = gdefRecord != nullptr;

        if(result.font.layout.hasGdef) {
            if(!GdefTable_Parse(file, *gdefRecord, result.font.maxp.numGlyphs, &result.font.layout.gdef)) {
                return false;
            }
        }

        // gsub table parse
        const TableRecord* gsubRecord = FindTableRecord(result, kTagGsub);

        result.font.layout.hasGsub = gsubRecord != nullptr;

        if(result.font.layout.hasGsub) {
            if(!GsubTable_Parse(file, *gsubRecord, result.font.maxp.numGlyphs, &result.font.layout.gsub)) {
                return false;
            }
        }

        *outResult = std::move(result);
        return true;
    }

}