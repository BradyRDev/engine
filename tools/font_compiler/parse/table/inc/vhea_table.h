#ifndef FONT_VHEA_TABLE_H_
#define FONT_VHEA_TABLE_H_

#include <font_file.h>
#include <font_types.h>

namespace Font {

    struct VheaTable {
        u32 version = 0;

        i16 ascender = 0;
        i16 descender = 0;
        i16 lineGap = 0;

        u16 advanceHeightMax = 0;

        i16 minTopSideBearing = 0;
        i16 minBottomSideBearing = 0;
        i16 yMaxExtent = 0;

        i16 caretSlopeRise = 0;
        i16 caretSlopeRun = 0;
        i16 caretOffset = 0;

        i16 metricDataFormat = 0;
        u16 numberOfVMetrics = 0;
    };

    bool VheaTable_Parse(const FontFile& file, const TableRecord& record, VheaTable* outTable);

}

#endif	