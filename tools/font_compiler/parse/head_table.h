#ifndef WM_HEAD_TABLE_H_
#define WM_HEAD_TABLE_H_

#include "font_file.h"
#include "font_types.h"

#include <cstdint>

namespace Font {

    struct FontHeadTable {
        uint32_t version = 0;
        uint32_t fontRevision = 0;
        uint32_t checksumAdjustment = 0;
        uint32_t magicNumber = 0;

        uint16_t flags = 0;
        uint16_t unitsPerEm = 0;

        int16_t xMin = 0;
        int16_t yMin = 0;
        int16_t xMax = 0;
        int16_t yMax = 0;

        uint16_t macStyle = 0;
        uint16_t lowestRecPPEM = 0;

        int16_t fontDirectionHint = 0;
        int16_t indexToLocFormat = 0;
        int16_t glyphDataFormat = 0;
    };

    bool FontHeadTable_Parse(const FontFile& file, const FontTableRecord& record, FontHeadTable* outTable);
}

#endif