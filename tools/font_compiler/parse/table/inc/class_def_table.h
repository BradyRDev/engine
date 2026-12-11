#ifndef FONT_CLASS_DEF_TABLE_H_
#define FONT_CLASS_DEF_TABLE_H_

#include <font_types.h>
#include <core/array.h>

namespace Font {

    struct GlyphClassRecord {
        u16 glyphId = 0;
        u16 classId = 0;
    };

    struct ClassDefTable {
        Container::Array<GlyphClassRecord> classes;
    };

    u16 ClassDefTable_GetClass(const ClassDefTable& table, u16 glyphId);

    bool ClassDefTable_Parse(const u8* tableData, u32 tableSize, u16 numGlyphs, ClassDefTable* outTable);
}

#endif