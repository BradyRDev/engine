#include "hmtx_table.h"

#include <font_endian.h>

#include <cstdio>
#include <utility>

namespace Font {

	static constexpr u32 kLongHorizontalMetricSize = 4;
	static constexpr u32 kLeftSideBearingSize = 2;

    bool HmtxTable_Parse(const FontFile& file, ParseResult* result) {
        if(result == nullptr) {
            std::printf("Font hmtx error: parse result is null.\n");
            return false;
        }

        result->font.hmtx = {};

        if(file.data == nullptr) {
            std::printf("Font hmtx error: font file has no data.\n");
            return false;
        }

        const TableRecord* record = FindTable(*result, kTagHmtx);

        if(record == nullptr) {
            std::printf("Font hmtx error: required 'hmtx' table is missing.\n");
            return false;
        }

        const u32 glyphCount = result->font.maxp.numGlyphs;
        const u32 horizontalMetricCount = result->font.hhea.numberOfHMetrics;

        if(glyphCount == 0) {
            std::printf("Font hmtx error: font contains zero glyphs.\n");
            return false;
        }

        if(horizontalMetricCount == 0) {
            std::printf("Font hmtx error: numberOfHMetrics is zero.\n");
            return false;
        }

        if(horizontalMetricCount > glyphCount) {
            std::printf(
                "Font hmtx error: numberOfHMetrics (%u) exceeds glyph count (%u).\n",
                horizontalMetricCount,
                glyphCount);

            return false;
        }

        const u32 compressedMetricCount = glyphCount - horizontalMetricCount;
        const u64 fullMetricsSize = static_cast<u64>(horizontalMetricCount) * kLongHorizontalMetricSize;
        const u64 compressedMetricsSize = static_cast<u64>(compressedMetricCount) * kLeftSideBearingSize;
        const u64 requiredSize = fullMetricsSize + compressedMetricsSize;

        if(requiredSize > record->length) {
            std::printf(
                "Font hmtx error: table is too small. Expected at least %llu bytes, found %u.\n",
                static_cast<unsigned long long>(requiredSize),
                record->length);

            return false;
        }

        const u64 tableOffset = record->offset;

        if(tableOffset > file.size || requiredSize > file.size - tableOffset) {
            std::printf("Font hmtx error: table lies outside file bounds.\n");
            return false;
        }

        const u8* data = file.data + tableOffset;

        HmtxTable table = {};
        table.metrics.resize(glyphCount);

        u16 lastAdvanceWidth = 0;

        for(u32 glyphIndex = 0; glyphIndex < horizontalMetricCount; ++glyphIndex) {
            const u64 metricOffset = static_cast<u64>(glyphIndex) * kLongHorizontalMetricSize;

            HorizontalMetric metric = {};

            metric.advanceWidth = ReadBigEndian16(data + metricOffset + 0);
            metric.leftSideBearing = ReadSignedBigEndian16(data + metricOffset + 2);
            table.metrics[glyphIndex] = metric;
            lastAdvanceWidth = metric.advanceWidth;
        }

        const u8* compressedData = data + fullMetricsSize;

        for(u32 glyphIndex = horizontalMetricCount; glyphIndex < glyphCount; ++glyphIndex) {
            const u32 compressedIndex = glyphIndex - horizontalMetricCount;
            const u64 bearingOffset = static_cast<u64>(compressedIndex) * kLeftSideBearingSize;

            HorizontalMetric metric = {};

            metric.advanceWidth = lastAdvanceWidth;
            metric.leftSideBearing = ReadSignedBigEndian16(compressedData + bearingOffset);
            table.metrics[glyphIndex] = metric;
        }

        result->font.hmtx = std::move(table);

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