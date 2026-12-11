#ifndef FONT_MAXP_TABLE_H_
#define FONT_MAXP_TABLE_H_

#include <font_file.h>
#include <font_types.h>

namespace Font {

    enum class MaxpVersion {
        Unknown,
        Version05,
        Version10
    };

    struct MaxpTable {
        u32 version = 0;
        u16 numGlyphs = 0;

        MaxpVersion parsedVersion = MaxpVersion::Unknown;
    };

    bool MaxpTable_Parse(const FontFile& file, const TableRecord& record, MaxpTable* outTable);

    const char* MaxpVersion_ToString(MaxpVersion version);
}

#endif