#ifndef FONT_VMTX_TABLE_H_
#define FONT_VMTX_TABLE_H_

#include <font_file.h>
#include <font_types.h>
#include <core/array.h>

namespace Font {

    struct VerticalMetric {
        u16 advanceHeight = 0;
        i16 topSideBearing = 0;
    };

    struct VmtxTable {
        Container::Array<VerticalMetric> metrics;

        u32 fullMetricCount = 0;
        u32 compressedMetricCount = 0;
    };

    bool VmtxTable_Parse(const FontFile& file, const TableRecord& record, u16 numGlyphs, u16 numberOfVMetrics, VmtxTable* outTable);

}

#endif