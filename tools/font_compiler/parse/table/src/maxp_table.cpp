#include "maxp_table.h"
#include "font_endian.h"

#include <cstdio>

namespace Font {

    const char* MaxpVersion_ToString(
        MaxpVersion version) {
        switch(version) {
            case MaxpVersion::Version05:
                return "0.5";

            case MaxpVersion::Version10:
                return "1.0";

            default:
                return "Unknown";
        }
    }

    bool MaxpTable_Parse(const FontFile& file, ParseResult* result) {
        
        if(!result) {
            std::printf("Font maxp error: parse result is null.\n");
            return false;
        }

        result->font.maxp = {};

        if(!file.data) {
            std::printf("Font maxp error: font file has no data.\n");
            return false;
        }

        const TableRecord* record = FindTable(*result, kTagMaxp);

        if(!record) {
            std::printf("Font maxp error: required 'maxp' table is missing.\n");
            return false;
        }

        if(record->length < 6) {
            std::printf("Font maxp error: table is too small.\n");
            return false;
        }

        const u64 offset = record->offset;
        const u64 length = record->length;

        if(offset > file.size || length > file.size - offset) {
            std::printf("Font maxp error: table lies outside file bounds.\n");
            return false;
        }

        const u8* data = file.data + record->offset;

        MaxpTable table = {};

        table.version = ReadBigEndian32(data + 0);
        table.numGlyphs = ReadBigEndian16(data + 4);

        if(table.version == 0x00005000) {
            table.parsedVersion = MaxpVersion::Version05;
        }
        else if(table.version == 0x00010000) {
            table.parsedVersion = MaxpVersion::Version10;

            if(record->length < 32) {
                std::printf("Font maxp error: version 1.0 table must contain at least 32 bytes.\n");
                return false;
            }
        }
        else {
            std::printf("Font maxp error: unsupported version 0x%08X.\n", table.version);
            return false;
        }

        if(table.numGlyphs == 0) {
            std::printf("Font maxp error: font contains zero glyphs.\n");
            return false;
        }

        result->font.maxp = table;
        return true;
    }
}