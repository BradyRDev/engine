#include "maxp_table.h"
#include "font_endian.h"

#include <cstdio>

namespace Font {

    const char* FontMaxpVersion_ToString(
        FontMaxpVersion version) {
        switch(version) {
            case FontMaxpVersion::Version05:
                return "0.5";

            case FontMaxpVersion::Version10:
                return "1.0";

            default:
                return "Unknown";
        }
    }

    bool FontMaxpTable_Parse(const FontFile& file, const FontTableRecord& record, FontMaxpTable* outTable) {
        
        if(!outTable) {
            std::printf("Font maxp error: output table is null.\n");
            return false;
        }

        *outTable = {};

        if(!file.data) {
            std::printf("Font maxp error: font file has no data.\n");
            return false;
        }

        if(record.length < 6) {
            std::printf("Font maxp error: table is too small.\n");
            return false;
        }

        const uint64_t offset = record.offset;
        const uint64_t length = record.length;

        if(offset > file.size || length > file.size - offset) {
            std::printf("Font maxp error: table lies outside file bounds.\n");
            return false;
        }

        const uint8_t* data = file.data + record.offset;

        FontMaxpTable table = {};

        table.version = ReadBigEndian32(data + 0);
        table.numGlyphs = ReadBigEndian16(data + 4);

        if(table.version == 0x00005000) {
            table.parsedVersion = FontMaxpVersion::Version05;
        }
        else if(table.version == 0x00010000) {
            table.parsedVersion = FontMaxpVersion::Version10;

            if(record.length < 32) {
                std::printf("Font maxp error: version 1.0 table must contain at least 32 bytes.\n");
                return false;
            }
        }
        else {
            std::printf(
                "Font maxp error: unsupported version 0x%08X.\n",
                table.version);

            return false;
        }

        if(table.numGlyphs == 0) {
            std::printf("Font maxp error: font contains zero glyphs.\n");
            return false;
        }

        *outTable = table;
        return true;
    }
}