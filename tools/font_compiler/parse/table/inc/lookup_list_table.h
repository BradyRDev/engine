#ifndef FONT_LOOKUP_LIST_TABLE_H_
#define FONT_LOOKUP_LIST_TABLE_H_

#include <font_types.h>
#include <core/array.h>

namespace Font {

    enum LookupFlag : u16 {
        kLookupFlagRightToLeft = 0x0001,
        kLookupFlagIgnoreBaseGlyphs = 0x0002,
        kLookupFlagIgnoreLigatures = 0x0004,
        kLookupFlagIgnoreMarks = 0x0008,
        kLookupFlagUseMarkFilteringSet = 0x0010,
        kLookupFlagMarkAttachmentMask = 0xFF00
    };

    struct LookupTable {
        u16 lookupType = 0;
        u16 resolvedLookupType = 0;
        u16 lookupFlag = 0;

        Container::Array<u16> subTableOffsets;

        bool hasMarkFilteringSet = false;
        u16 markFilteringSet = 0;

        u16 sourceOffset = 0;
    };

    struct LookupList {
        Container::Array<LookupTable> lookups;
    };

    bool LookupList_Parse(const u8* tableData, u32 tableSize, LookupList* outList);

}

#endif