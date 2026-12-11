#include "os2_table.h"

#include <font_endian.h>
#include <cstdio>

namespace Font {

    static constexpr u32 kOS2Version0Size = 78;
    static constexpr u32 kOS2Version1Size = 86;
    static constexpr u32 kOS2Version2Size = 96;
    static constexpr u32 kOS2Version5Size = 100;

    static u32 OS2Table_GetMinimumSize(u16 version) {
        switch(version) {
            case 0:
                return kOS2Version0Size;

            case 1:
                return kOS2Version1Size;

            case 2:
            case 3:
            case 4:
                return kOS2Version2Size;

            case 5:
                return kOS2Version5Size;

            default:
                return 0;
        }
    }

    bool OS2Table_Parse(const FontFile& file, const TableRecord& record, OS2Table* outTable) {
        if(outTable == nullptr) {
            std::printf("Font OS/2 error: output table is null.\n");
            return false;
        }

        *outTable = {};

        if(file.data == nullptr) {
            std::printf("Font OS/2 error: font file has no data.\n");
            return false;
        }

        const u64 tableOffset = record.offset;
        const u64 tableLength = record.length;

        if(tableOffset > file.size || tableLength > file.size - tableOffset) {
            std::printf("Font OS/2 error: table lies outside file bounds.\n");
            return false;
        }

        if(tableLength < 2) {
            std::printf("Font OS/2 error: table is too small to contain a version.\n");
            return false;
        }

        const u8* data = file.data + tableOffset;
        OS2Table table = {};

        table.version = ReadBigEndian16(data + 0);

        const u32 minimumSize = OS2Table_GetMinimumSize(table.version);

        if(minimumSize == 0) {
            std::printf("Font OS/2 error: unsupported version %u.\n", table.version);
            return false;
        }

        if(tableLength < minimumSize) {
            std::printf(
                "Font OS/2 error: version %u requires at least %u bytes, but table has %llu.\n",
                table.version,
                minimumSize,
                static_cast<unsigned long long>(tableLength));

            return false;
        }

        table.averageCharWidth = ReadSignedBigEndian16(data + 2);
        table.weightClass = ReadBigEndian16(data + 4);
        table.widthClass = ReadBigEndian16(data + 6);
        table.typeFlags = ReadBigEndian16(data + 8);
        table.subscriptXSize = ReadSignedBigEndian16(data + 10);
        table.subscriptYSize = ReadSignedBigEndian16(data + 12);
        table.subscriptXOffset = ReadSignedBigEndian16(data + 14);
        table.subscriptYOffset = ReadSignedBigEndian16(data + 16);
        table.superscriptXSize = ReadSignedBigEndian16(data + 18);
        table.superscriptYSize = ReadSignedBigEndian16(data + 20);
        table.superscriptXOffset = ReadSignedBigEndian16(data + 22);
        table.superscriptYOffset = ReadSignedBigEndian16(data + 24);
        table.strikeoutSize = ReadSignedBigEndian16(data + 26);
        table.strikeoutPosition = ReadSignedBigEndian16(data + 28);
        table.familyClass = ReadSignedBigEndian16(data + 30);

        for(u32 index = 0; index < 10; ++index) {
            table.panose[index] = data[32 + index];
        }

        table.unicodeRange1 = ReadBigEndian32(data + 42);
        table.unicodeRange2 = ReadBigEndian32(data + 46);
        table.unicodeRange3 = ReadBigEndian32(data + 50);
        table.unicodeRange4 = ReadBigEndian32(data + 54);

        for(u32 index = 0; index < 4; ++index) {
            table.vendorId[index] = data[58 + index];
        }

        table.selectionFlags = ReadBigEndian16(data + 62);
        table.firstCharIndex = ReadBigEndian16(data + 64);
        table.lastCharIndex = ReadBigEndian16(data + 66);
        table.typoAscender = ReadSignedBigEndian16(data + 68);
        table.typoDescender = ReadSignedBigEndian16(data + 70);
        table.typoLineGap = ReadSignedBigEndian16(data + 72);
        table.winAscent = ReadBigEndian16(data + 74);
        table.winDescent = ReadBigEndian16(data + 76);

        if(table.version >= 1) {
            table.codePageRange1 = ReadBigEndian32(data + 78);
            table.codePageRange2 = ReadBigEndian32(data + 82);
        }

        if(table.version >= 2) {
            table.xHeight = ReadSignedBigEndian16(data + 86);
            table.capHeight = ReadSignedBigEndian16(data + 88);
            table.defaultChar = ReadBigEndian16(data + 90);
            table.breakChar = ReadBigEndian16(data + 92);
            table.maxContext = ReadBigEndian16(data + 94);
        }

        if(table.version >= 5) {
            table.lowerOpticalPointSize = ReadBigEndian16(data + 96);
            table.upperOpticalPointSize = ReadBigEndian16(data + 98);
        }

        if(table.weightClass == 0 ||
            table.weightClass > 1000) {
            std::printf("Font OS/2 error: weight class %u is outside the supported range 1-1000.\n", table.weightClass);
            return false;
        }

        if(table.widthClass < 1 || table.widthClass > 9) {
            std::printf("Font OS/2 error: width class %u is outside the valid range 1-9.\n", table.widthClass);
            return false;
        }

        *outTable = table;
        return true;
    }

}