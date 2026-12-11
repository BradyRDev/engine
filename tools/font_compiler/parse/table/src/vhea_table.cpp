#include "vhea_table.h"

#include <font_endian.h>

#include <cstdio>

namespace Font {

    static constexpr u32 kVheaTableSize = 36;
    static constexpr u32 kVheaVersion10 = 0x00010000;
    static constexpr u32 kVheaVersion11 = 0x00011000;

    bool VheaTable_Parse(const FontFile& file, const TableRecord& record, VheaTable* outTable) {
        if(outTable == nullptr) {
            std::printf("Font vhea error: output table is null.\n");
            return false;
        }

        *outTable = {};

        if(file.data == nullptr) {
            std::printf("Font vhea error: font file has no data.\n");
            return false;
        }

        static constexpr u32 kVheaTableSize = 36;
        static constexpr u32 kVheaVersion10 = 0x00010000;
        static constexpr u32 kVheaVersion11 = 0x00011000;

        const u64 tableOffset = record.offset;
        const u64 tableLength = record.length;

        if(tableOffset > file.size || tableLength > file.size - tableOffset) {
            std::printf("Font vhea error: table lies outside file bounds.\n");
            return false;
        }

        if(tableLength < kVheaTableSize) {
            std::printf("Font vhea error: table is smaller than %u bytes.\n", kVheaTableSize);
            return false;
        }

        const u8* data = file.data + tableOffset;

        VheaTable table = {};

        table.version = ReadBigEndian32(data + 0);
        table.ascender = ReadSignedBigEndian16(data + 4);
        table.descender = ReadSignedBigEndian16(data + 6);
        table.lineGap = ReadSignedBigEndian16(data + 8);
        table.advanceHeightMax = ReadBigEndian16(data + 10);
        table.minTopSideBearing = ReadSignedBigEndian16(data + 12);
        table.minBottomSideBearing = ReadSignedBigEndian16(data + 14);
        table.yMaxExtent = ReadSignedBigEndian16(data + 16);
        table.caretSlopeRise = ReadSignedBigEndian16(data + 18);
        table.caretSlopeRun = ReadSignedBigEndian16(data + 20);
        table.caretOffset = ReadSignedBigEndian16(data + 22);

        for(u32 reservedOffset = 24; reservedOffset <= 30; reservedOffset += 2) {
            if(ReadSignedBigEndian16(data + reservedOffset) != 0) {
                std::printf("Font vhea error: reserved field at offset %u is not zero.\n", reservedOffset);
                return false;
            }
        }

        table.metricDataFormat = ReadSignedBigEndian16(data + 32);
        table.numberOfVMetrics = ReadBigEndian16(data + 34);

        if(table.version != kVheaVersion10 && table.version != kVheaVersion11) {
            std::printf("Font vhea error: unsupported version 0x%08X.\n", table.version);
            return false;
        }

        if(table.metricDataFormat != 0) {
            std::printf("Font vhea error: unsupported metric data format %d.\n", table.metricDataFormat);
            return false;
        }

        if(table.numberOfVMetrics == 0) {
            std::printf("Font vhea error: numberOfVMetrics is zero.\n");
            return false;
        }

        *outTable = table;
        return true;
    }

}