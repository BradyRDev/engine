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

    bool MaxpTable_Parse(const FontFile& file, const TableRecord& record, MaxpTable* outTable) {
        
        if(outTable == nullptr) {
            std::printf("Font maxp error: output table is null.\n");
            return false;
        }

        *outTable = {};

        if(file.data == nullptr) {
            std::printf("Font maxp error: font file has no data.\n");
            return false;
        }

        const u64 tableOffset = record.offset;
        const u64 tableLength = record.length;

        if(tableOffset > file.size || tableLength > file.size - tableOffset) {
            std::printf("Font maxp error: table lies outside file bounds.\n");
            return false;
        }

        static constexpr u32 kMaxpVersion05Size = 6;
        static constexpr u32 kMaxpVersion10Size = 32;

        const u8* data = file.data + tableOffset;

        if(tableLength < kMaxpVersion05Size) {
            std::printf("Font maxp error: table is too small.\n");
            return false;
        }

        MaxpTable table = {};

        table.version = ReadBigEndian32(data + 0);
        table.numGlyphs = ReadBigEndian16(data + 4);

        switch(table.version) {
            case 0x00005000:
            {
                table.parsedVersion = MaxpVersion::Version05;
                break;
            }

            case 0x00010000:
            {
                if(tableLength < kMaxpVersion10Size) {
                    std::printf("Font maxp error: version 1.0 requires at least %u bytes.\n", kMaxpVersion10Size);
                    return false;
                }

                table.parsedVersion = MaxpVersion::Version10;
                break;
            }

            default:
            {
                std::printf("Font maxp error: unsupported version 0x%08X.\n", table.version);
                return false;
            }
        }

        if(table.numGlyphs == 0) {
            std::printf("Font maxp error: font contains zero glyphs.\n");
            return false;
        }

        *outTable = table;
        return true;
    }
}