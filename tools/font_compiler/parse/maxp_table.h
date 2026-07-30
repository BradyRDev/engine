#ifndef WM_MAXP_TABLE_H_
#define WM_MAXP_TABLE_H_

#include "font_file.h"
#include "font_types.h"

#include <cstdint>

namespace Font {

    enum class FontMaxpVersion {
        Unknown,
        Version05,
        Version10
    };

    struct FontMaxpTable {
        uint32_t version = 0;
        uint16_t numGlyphs = 0;

        FontMaxpVersion parsedVersion = FontMaxpVersion::Unknown;
    };

    bool FontMaxpTable_Parse(const FontFile& file, const FontTableRecord& record, FontMaxpTable* outTable);

    const char* FontMaxpVersion_ToString(FontMaxpVersion version);
}

#endif