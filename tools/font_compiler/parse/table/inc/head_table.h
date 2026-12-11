#ifndef FONT_HEAD_TABLE_H_
#define FONT_HEAD_TABLE_H_

#include <font_file.h>
#include <font_types.h>

namespace Font {

    struct HeadTable {
        u32 version = 0;
        u32 fontRevision = 0;
        u32 checksumAdjustment = 0;
        u32 magicNumber = 0;

        u16 flags = 0;
        u16 unitsPerEm = 0;

        i16 xMin = 0;
        i16 yMin = 0;
        i16 xMax = 0;
        i16 yMax = 0;

        u16 macStyle = 0;
        u16 lowestRecPPEM = 0;

        i16 fontDirectionHint = 0;
        i16 indexToLocFormat = 0;
        i16 glyphDataFormat = 0;
    };

    bool HeadTable_Parse(const FontFile& file, const TableRecord& record, HeadTable* outTable);
}

#endif