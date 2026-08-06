#include "vhea_table.h"

#include <font_endian.h>

namespace Font {

    static constexpr u32 kVheaTableSize = 36;
    static constexpr u32 kVheaVersion10 = 0x00010000;
    static constexpr u32 kVheaVersion11 = 0x00011000;

    bool VheaTable_Parse(const FontFile& file, ParseResult* result) {
        if(result == nullptr) {
            std::printf("Font vhea error: parse result is null.\n");
            return false;
        }

        result->font.vhea = {};

        if(file.data == nullptr) {
            std::printf("Font vhea error: font file has no data.\n");
            return false;
        }

        const TableRecord* vheaRecord = FindTable(*result, kTagVhea);
        const TableRecord* vmtxRecord = FindTable(*result, kTagVmtx);

        // Vertical metrics are optional, but the tables must
        // appear as a pair.
        if(vheaRecord == nullptr && vmtxRecord == nullptr) {
            result->font.hasVerticalMetrics = false;
            return true;
        }

        if(vheaRecord == nullptr || vmtxRecord == nullptr) {
            std::printf("Font vertical metrics error : 'vhea' and 'vmtx' must either both be present or both be absent.\n");
            return false;
        }

        const u64 tableOffset = vheaRecord->offset;
        const u64 tableLength = vheaRecord->length;

        if(tableOffset > file.size || tableLength > file.size - tableOffset) {
            std::printf("Font vhea error: table lies outside file bounds.\n");
            return false;
        }

        if(tableLength < kVheaTableSize) {
            std::printf("Font vhea error: table is smaller than 36 bytes.\n");
            return false;
        }

        const u8* data = file.data + tableOffset;
        VheaTable table = {};

        table.version = ReadBigEndian32(data + 0);

        if(table.version != kVheaVersion10 && table.version != kVheaVersion11) {
            std::printf("Font vhea error: unsupported version 0x%08X.\n", table.version);
            return false;
        }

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

        // Offsets 24 through 31 contain four reserved i16s.
        for(u32 reservedOffset = 24; reservedOffset <= 30; reservedOffset += 2) {
            if(ReadSignedBigEndian16(data + reservedOffset) != 0) {
                std::printf("Font vhea error: reserved field at offset %u is not zero.\n", reservedOffset);
                return false;
            }
        }

        table.metricDataFormat = ReadSignedBigEndian16(data + 32);

        if(table.metricDataFormat != 0) {
            std::printf("Font vhea error: unsupported metric data format %d.\n", table.metricDataFormat);
            return false;
        }

        table.numberOfVMetrics = ReadBigEndian16(data + 34);

        const u32 glyphCount = result->font.maxp.numGlyphs;

        if(table.numberOfVMetrics == 0 || table.numberOfVMetrics > glyphCount) {
            std::printf("Font vhea error: numberOfVMetrics %u is invalid for %u glyphs.\n", table.numberOfVMetrics, glyphCount);
            return false;
        }

        result->font.vhea = table;
        result->font.hasVerticalMetrics = true;

        return true;
    }

}