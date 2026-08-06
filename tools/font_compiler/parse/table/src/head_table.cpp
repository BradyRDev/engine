#include "head_table.h"
#include "font_endian.h"

#include <core/types.h>
#include <cstdio>

namespace Font {

    constexpr u32 kHeadTable_MinSize = 54;
    constexpr u32 kHeadTable_Magic = 0x5F0F3CF5;

    bool HeadTable_Parse(const FontFile& file, ParseResult* result) {

        if(!result) {
            std::printf("Font head error: parse result is null.\n");
            return false;
        }

        result->font.head = {};

        if(!file.data) {
            std::printf("Font head error: font file has no data.\n");
            return false;
        }

        const TableRecord* record = FindTable(*result, kTagHead);

        if(!record) {
            std::printf("Font head error: required 'head' table is missing.\n");
            return false;
        }

        if(record->length < kHeadTable_MinSize) {
            std::printf(
                "Font head error: table is too small. "
                "Expected at least %u bytes, found %u.\n",
                kHeadTable_MinSize,
                record->length);

            return false;
        }

        const u64 offset = record->offset;
        const u64 length = record->length;

        if(offset > file.size || length > file.size - offset) {
            std::printf("Font head error: table lies outside file bounds.\n");
            return false;
        }

        const u8* data = file.data + record->offset;

        HeadTable table = {};

        table.version = ReadBigEndian32(data + 0);
        table.fontRevision = ReadBigEndian32(data + 4);
        table.checksumAdjustment = ReadBigEndian32(data + 8);
        table.magicNumber = ReadBigEndian32(data + 12);
        table.flags = ReadBigEndian16(data + 16);
        table.unitsPerEm = ReadBigEndian16(data + 18);
        table.xMin = ReadSignedBigEndian16(data + 36);
        table.yMin = ReadSignedBigEndian16(data + 38);
        table.xMax = ReadSignedBigEndian16(data + 40);
        table.yMax = ReadSignedBigEndian16(data + 42);
        table.macStyle = ReadBigEndian16(data + 44);
        table.lowestRecPPEM = ReadBigEndian16(data + 46);
        table.fontDirectionHint = ReadSignedBigEndian16(data + 48);
        table.indexToLocFormat = ReadSignedBigEndian16(data + 50);
        table.glyphDataFormat = ReadSignedBigEndian16(data + 52);

        if(table.version != 0x00010000) {
            std::printf("Font head error: unsupported table version 0x%08X.\n", table.version);
            return false;
        }

        if(table.magicNumber != kHeadTable_Magic) {
            std::printf("Font head error : invalid magic number 0x % 08X.\n", table.magicNumber);
            return false;
        }

        if(table.unitsPerEm < 16 || table.unitsPerEm > 16384) {
            std::printf("Font head error: invalid unitsPerEm value %u.\n", table.unitsPerEm);
            return false;
        }

        if(table.indexToLocFormat != 0 && table.indexToLocFormat != 1) {
            std::printf("Font head error: unsupported indexToLocFormat %d.\n", table.indexToLocFormat);
            return false;
        }

        if(table.glyphDataFormat != 0) {
            std::printf("Font head error: unsupported glyphDataFormat %d.\n", table.glyphDataFormat);
            return false;
        }

        result->font.head = table;
        return true;
    }

}