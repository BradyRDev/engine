#include "hmtx_table.h"

#include <font_endian.h>
#include <cstdio>
#include <utility>

namespace Font {

	static constexpr u32 kLongHorizontalMetricSize = 4;
	static constexpr u32 kLeftSideBearingSize = 2;

    bool HmtxTable_Parse(const FontFile& file, const TableRecord& record, u16 numGlyphs, u16 numberOfHMetrics, HmtxTable* outTable) {
        if(outTable == nullptr) {
            std::printf("Font hmtx error: output table is null.\n");
            return false;
        }

        *outTable = {};

        if(file.data == nullptr) {
            std::printf("Font hmtx error: font file has no data.\n");
            return false;
        }

        if(numGlyphs == 0) {
            std::printf("Font hmtx error: glyph count is zero.\n");
            return false;
        }

        if(numberOfHMetrics == 0 || numberOfHMetrics > numGlyphs) {
            std::printf("Font hmtx error: numberOfHMetrics %u is invalid for %u glyphs.\n", numberOfHMetrics, numGlyphs);
            return false;
        }

        const u64 tableOffset = record.offset;
        const u64 tableLength = record.length;

        if(tableOffset > file.size || tableLength > file.size - tableOffset) {
            std::printf("Font hmtx error: table lies outside file bounds.\n");
            return false;
        }

        const u32 compressedMetricCount = static_cast<u32>(numGlyphs) - static_cast<u32>(numberOfHMetrics);
        const u64 expectedSize = static_cast<u64>(numberOfHMetrics) * 4ull + static_cast<u64>(compressedMetricCount) * 2ull;

        if(tableLength < expectedSize) {
            std::printf(
                "Font hmtx error: table is too small. Expected at least %llu bytes, found %llu bytes.\n",
                static_cast<unsigned long long>(expectedSize),
                static_cast<unsigned long long>(tableLength));

            return false;
        }

        const u8* data = file.data + tableOffset;

        HmtxTable table = {};

        table.metrics.resize(numGlyphs);

        table.fullMetricCount = numberOfHMetrics;
        table.compressedMetricCount = compressedMetricCount;
        u64 cursor = 0;

        for(u32 glyphIndex = 0; glyphIndex < numberOfHMetrics; ++glyphIndex) {
            HorizontalMetric metric = {};

            metric.advanceWidth = ReadBigEndian16(data + cursor);
            metric.leftSideBearing = ReadSignedBigEndian16(data + cursor + 2);
            table.metrics[glyphIndex] = metric;

            cursor += 4;
        }

        const u16 repeatedAdvanceWidth = table.metrics[numberOfHMetrics - 1u].advanceWidth;

        for(u32 glyphIndex = numberOfHMetrics; glyphIndex < numGlyphs; ++glyphIndex) {
            HorizontalMetric metric = {};

            metric.advanceWidth = repeatedAdvanceWidth;
            metric.leftSideBearing = ReadSignedBigEndian16(data + cursor);
            table.metrics[glyphIndex] = metric;
            cursor += 2;
        }

        *outTable = std::move(table);
        return true;
	}

    bool HmtxTable_GetMetric(const HmtxTable& table, u32 glyphIndex, const HorizontalMetric** outMetric) {
        if(outMetric == nullptr) {
            return false;
        }

        *outMetric = nullptr;

        if(glyphIndex >= table.metrics.size()) {
            return false;
        }

        *outMetric = &table.metrics[glyphIndex];
        return true;
    }
}