#ifndef FONT_HMTX_TABLE_H_
#define FONT_HMTX_TABLE_H_

#include <font_file.h>
#include <font_types.h>
#include <core/array.h>

namespace Font {

    struct HorizontalMetric {
        u16 advanceWidth = 0;
        i16 leftSideBearing = 0;
    };

    struct HmtxTable {
        Container::Array<HorizontalMetric> metrics;

        u32 fullMetricCount = 0;
        u32 compressedMetricCount = 0;
    };

	bool HmtxTable_Parse(const FontFile& file, const TableRecord& record, u16 numGlyphs, u16 numberOfHMetrics, HmtxTable* outTable);

	bool HmtxTable_GetMetric(const HmtxTable& table, u32 glyphIndex, const HorizontalMetric** outMetric);
}

#endif