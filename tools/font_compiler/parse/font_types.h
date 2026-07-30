#ifndef WM_FONT_TYPES_H_
#define WM_FONT_TYPES_H_

#include <cstdint>

namespace Font {

    constexpr uint32_t kMaxTables = 256;

    enum class FontType {
        Unknown,
        TrueType,
        OpenType,
        AppleTrueType,
        Type1
    };

    struct FontOffsetTable {
        uint32_t scalerType;

        uint16_t numTables;
        uint16_t searchRange;
        uint16_t entrySelector;
        uint16_t rangeShift;
    };

    struct FontTableRecord {
        uint32_t tag;
        uint32_t checksum;
        uint32_t offset;
        uint32_t length;
    };
}

#endif