#ifndef FONT_OS2_TABLE_H_
#define FONT_OS2_TABLE_H_

#include <font_file.h>
#include <font_types.h>

namespace Font {

    struct OS2Table {
        u16 version = 0;

        i16 averageCharWidth = 0;
        u16 weightClass = 0;
        u16 widthClass = 0;
        u16 typeFlags = 0;

        i16 subscriptXSize = 0;
        i16 subscriptYSize = 0;
        i16 subscriptXOffset = 0;
        i16 subscriptYOffset = 0;

        i16 superscriptXSize = 0;
        i16 superscriptYSize = 0;
        i16 superscriptXOffset = 0;
        i16 superscriptYOffset = 0;

        i16 strikeoutSize = 0;
        i16 strikeoutPosition = 0;

        i16 familyClass = 0;

        u8 panose[10] = {};

        u32 unicodeRange1 = 0;
        u32 unicodeRange2 = 0;
        u32 unicodeRange3 = 0;
        u32 unicodeRange4 = 0;

        u8 vendorId[4] = {};

        u16 selectionFlags = 0;

        u16 firstCharIndex = 0;
        u16 lastCharIndex = 0;

        i16 typoAscender = 0;
        i16 typoDescender = 0;
        i16 typoLineGap = 0;

        u16 winAscent = 0;
        u16 winDescent = 0;

        // Version 1+
        u32 codePageRange1 = 0;
        u32 codePageRange2 = 0;

        // Version 2+
        i16 xHeight = 0;
        i16 capHeight = 0;

        u16 defaultChar = 0;
        u16 breakChar = 0;
        u16 maxContext = 0;

        // Version 5
        u16 lowerOpticalPointSize = 0;
        u16 upperOpticalPointSize = 0;
    };

    bool OS2Table_Parse(const FontFile& file, const TableRecord& record, OS2Table* outTable);

}

#endif