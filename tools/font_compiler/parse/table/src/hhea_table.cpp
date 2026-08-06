#include "hhea_table.h"

#include <font_endian.h>

#include <cstdio>
#include <utility>

namespace Font {

	static constexpr u32 kHheaTableSize = 36;

    bool HheaTable_Parse(const FontFile& file, ParseResult* result) {
        if(result == nullptr) {
            std::printf("Font hhea error: parse result is null.\n");
            return false;
        }

        result->font.hhea = {};

        if(file.data == nullptr) {
            std::printf("Font hhea error: font file has no data.\n");
            return false;
        }

        const TableRecord* record = FindTable(*result, kTagHhea);

        if(record == nullptr) {
            std::printf("Font hhea error: required 'hhea' table is missing.\n");
            return false;
        }

        if(record->length < kHheaTableSize) {
            std::printf("Font hhea error: table is too small.\n");
            return false;
        }

        if(record->offset > file.size || record->length > file.size - record->offset) {
            std::printf("Font hhea error: table lies outside the file.\n");
            return false;
        }

        const u8* data = file.data + record->offset;

        HheaTable table = {};

        table.version = ReadBigEndian32(data + 0);
        table.ascender = ReadSignedBigEndian16(data + 4);
        table.descender = ReadSignedBigEndian16(data + 6);
        table.lineGap = ReadSignedBigEndian16(data + 8);
        table.advanceWidthMax = ReadBigEndian16(data + 10);
        table.minLeftSideBearing = ReadSignedBigEndian16(data + 12);
        table.minRightSideBearing = ReadSignedBigEndian16(data + 14);
        table.xMaxExtent = ReadSignedBigEndian16(data + 16);
        table.caretSlopeRise = ReadSignedBigEndian16(data + 18);
        table.caretSlopeRun = ReadSignedBigEndian16(data + 20);
        table.caretOffset = ReadSignedBigEndian16(data + 22);

        //
        // Reserved fields
        //
        const i16 reserved1 = ReadSignedBigEndian16(data + 24);
        const i16 reserved2 = ReadSignedBigEndian16(data + 26);
        const i16 reserved3 = ReadSignedBigEndian16(data + 28);
        const i16 reserved4 = ReadSignedBigEndian16(data + 30);

        if(reserved1 != 0 || reserved2 != 0 || reserved3 != 0 || reserved4 != 0) {
            std::printf("Font hhea error: reserved fields are not zero.\n");
            return false;
        }

        table.metricDataFormat = ReadSignedBigEndian16(data + 32);

        if(table.metricDataFormat != 0) {
            std::printf("Font hhea error: unsupported metricDataFormat %d.\n", table.metricDataFormat);
            return false;
        }

        table.numberOfHMetrics = ReadBigEndian16(data + 34);

        if(table.numberOfHMetrics == 0) {
            std::printf("Font hhea error: numberOfHMetrics is zero.\n");
            return false;
        }

        if(table.numberOfHMetrics > result->font.maxp.numGlyphs) {
            std::printf("Font hhea error: numberOfHMetrics (%u) exceeds glyph count (%u).\n",
                table.numberOfHMetrics,
                result->font.maxp.numGlyphs);

            return false;
        }

        result->font.hhea = std::move(table);
        return true;
    }
}