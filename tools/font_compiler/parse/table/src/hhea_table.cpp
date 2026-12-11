#include "hhea_table.h"

#include <font_endian.h>

#include <cstdio>

namespace Font {

	static constexpr u32 kHheaTableSize = 36;

    bool HheaTable_Parse(const FontFile& file, const TableRecord& record, HheaTable* outTable) {
        if(outTable == nullptr) {
            std::printf("Font hhea error: output table is null.\n");
            return false;
        }

        *outTable = {};

        if(file.data == nullptr) {
            std::printf("Font hhea error: font file has no data.\n");
            return false;
        }

        static constexpr u32 kHheaTableSize = 36;
        static constexpr u32 kHheaVersion = 0x00010000;

        const u64 tableOffset = record.offset;
        const u64 tableLength = record.length;

        if(tableOffset > file.size || tableLength > file.size - tableOffset) {
            std::printf("Font hhea error: table lies outside file bounds.\n");
            return false;
        }

        if(tableLength < kHheaTableSize) {
            std::printf("Font hhea error: table is smaller than %u bytes.\n", kHheaTableSize);
            return false;
        }

        const u8* data = file.data + tableOffset;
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

        // Bytes 24–31 contain four reserved i16 values.
        for(u32 reservedOffset = 24; reservedOffset <= 30; reservedOffset += 2) {
            if(ReadSignedBigEndian16(data + reservedOffset) != 0) {
                std::printf("Font hhea error: reserved field at offset %u is not zero.\n", reservedOffset);
                return false;
            }
        }

        table.metricDataFormat = ReadSignedBigEndian16(data + 32);
        table.numberOfHMetrics = ReadBigEndian16(data + 34);

        if(table.version != kHheaVersion) {
            std::printf("Font hhea error: unsupported version 0x%08X.\n", table.version);
            return false;
        }

        if(table.metricDataFormat != 0) {
            std::printf("Font hhea error: unsupported metric data format %d.\n", table.metricDataFormat);
            return false;
        }

        if(table.numberOfHMetrics == 0) {
            std::printf("Font hhea error: numberOfHMetrics is zero.\n");
            return false;
        }

        *outTable = table;
        return true;
    }
}