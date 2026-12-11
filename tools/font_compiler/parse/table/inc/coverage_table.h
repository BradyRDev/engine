#ifndef FONT_COVERAGE_TABLE_H_
#define FONT_COVERAGE_TABLE_H_

#include <core/array.h>

namespace Font {

    struct CoverageTable {
        Container::Array<u16> glyphs;
    };

    bool CoverageTable_Parse(const u8* tableData, u32 tableSize, u16 numGlyphs, CoverageTable* outTable);

}

#endif