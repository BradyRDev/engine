#include "vmtx_table.h"

#include <font_endian.h>
#include <cstdio>
#include <utility>

namespace Font {

    bool VmtxTable_Parse(const FontFile& file, const TableRecord& record, u16 numGlyphs, u16 numberOfVMetrics, VmtxTable* outTable) {
        if(outTable == nullptr) {
            std::printf("Font vmtx error: output table is null.\n");
            return false;
        }

        *outTable = {};

        if(file.data == nullptr) {
            std::printf("Font vmtx error: font file has no data.\n");
            return false;
        }

        if(numGlyphs == 0) {
            std::printf("Font vmtx error: glyph count is zero.\n");
            return false;
        }

        if(numberOfVMetrics == 0 || numberOfVMetrics > numGlyphs) {
            std::printf("Font vmtx error: numberOfVMetrics %u is invalid for %u glyphs.\n", numberOfVMetrics, numGlyphs);
            return false;
        }

        const u64 tableOffset = record.offset;
        const u64 tableLength = record.length;

        if(tableOffset > file.size || tableLength > file.size - tableOffset) {
            std::printf("Font vmtx error: table lies outside file bounds.\n");
            return false;
        }

        const u32 compressedMetricCount = static_cast<u32>(numGlyphs) - static_cast<u32>(numberOfVMetrics);
        const u64 expectedSize = static_cast<u64>(numberOfVMetrics) * 4ull + static_cast<u64>(compressedMetricCount) * 2ull;

        if(tableLength < expectedSize) {
            std::printf(
                "Font vmtx error: table is too small. Expected at least %llu bytes, found %llu bytes.\n",
                static_cast<unsigned long long>(expectedSize),
                static_cast<unsigned long long>(tableLength));

            return false;
        }

        const u8* data = file.data + tableOffset;

        VmtxTable table = {};

        table.metrics.resize(numGlyphs);
        table.fullMetricCount = numberOfVMetrics;
        table.compressedMetricCount = compressedMetricCount;

        u64 cursor = 0;

        for(u32 glyphIndex = 0; glyphIndex < numberOfVMetrics; ++glyphIndex) {
            VerticalMetric metric = {};

            metric.advanceHeight = ReadBigEndian16(data + cursor);
            metric.topSideBearing = ReadSignedBigEndian16(data + cursor + 2);
            table.metrics[glyphIndex] = metric;

            cursor += 4;
        }

        const u16 repeatedAdvanceHeight = table.metrics[numberOfVMetrics - 1u].advanceHeight;

        for(u32 glyphIndex = numberOfVMetrics; glyphIndex < numGlyphs; ++glyphIndex) {
            VerticalMetric metric = {};

            metric.advanceHeight = repeatedAdvanceHeight;
            metric.topSideBearing = ReadSignedBigEndian16(data + cursor);
            table.metrics[glyphIndex] = metric;
            cursor += 2;
        }

        *outTable = std::move(table);
        return true;
    }

}