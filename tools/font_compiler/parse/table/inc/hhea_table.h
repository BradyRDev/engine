#ifndef FONT_HHEA_TABLE_H_
#define FONT_HHEA_TABLE_H_

#include <font_types.h>
#include <font_file.h>

namespace Font {

    struct HheaTable {
        u32 version = 0;

        i16 ascender = 0;
        i16 descender = 0;
        i16 lineGap = 0;

        u16 advanceWidthMax = 0;

        i16 minLeftSideBearing = 0;
        i16 minRightSideBearing = 0;
        i16 xMaxExtent = 0;

        i16 caretSlopeRise = 0;
        i16 caretSlopeRun = 0;
        i16 caretOffset = 0;

        i16 metricDataFormat = 0;
        u16 numberOfHMetrics = 0;
    };

	bool HheaTable_Parse(const FontFile& file, const TableRecord& record, HheaTable* outTable);
}

#endif	