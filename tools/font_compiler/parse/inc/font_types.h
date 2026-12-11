#ifndef FONT_TYPES_H_
#define FONT_TYPES_H_

#include <core/types.h>

namespace Font {

    constexpr u32 kMaxTables = 256;

    enum class FontType {
        Unknown,
        TrueType,
        OpenType,
        AppleTrueType,
        Type1
    };

    struct OffsetTable {
        u32 scalerType;

        u16 numTables;
        u16 searchRange;
        u16 entrySelector;
        u16 rangeShift;
    };

    struct TableRecord {
        u32 tag;
        u32 checksum;
        u32 offset;
        u32 length;
    };  

    constexpr u32 MakeTag(char a, char b, char c, char d) {
        return (u32(u8(a)) << 24) | (u32(u8(b)) << 16) | (u32(u8(c)) << 8) | u32(u8(d));
    }

    constexpr void FontTag_ToString(uint32_t tag, char outTag[5]) {
        outTag[0] = char((tag >> 24) & 0xFF);
        outTag[1] = char((tag >> 16) & 0xFF);
        outTag[2] = char((tag >> 8) & 0xFF);
        outTag[3] = char(tag & 0xFF);
        outTag[4] = '\0';
    }

    inline constexpr u32 kTagHead = MakeTag('h', 'e', 'a', 'd');
    inline constexpr u32 kTagMaxp = MakeTag('m', 'a', 'x', 'p');
    inline constexpr u32 kTagCmap = MakeTag('c', 'm', 'a', 'p');
    inline constexpr u32 kTagHhea = MakeTag('h', 'h', 'e', 'a');
    inline constexpr u32 kTagHmtx = MakeTag('h', 'm', 't', 'x');
    inline constexpr u32 kTagLoca = MakeTag('l', 'o', 'c', 'a');
    inline constexpr u32 kTagGlyf = MakeTag('g', 'l', 'y', 'f');
    inline constexpr u32 kTagVhea = MakeTag('v', 'h', 'e', 'a');
    inline constexpr u32 kTagVmtx = MakeTag('v', 'm', 't', 'x');
    inline constexpr u32 kTagOS2 =  MakeTag('O', 'S', '/', '2');
    inline constexpr u32 kTagGdef = MakeTag('G', 'D', 'E', 'F');
    inline constexpr u32 kTagGsub = MakeTag('G', 'S', 'U', 'B');
}

#endif