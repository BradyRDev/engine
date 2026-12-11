#include "class_def_table.h"

#include <font_endian.h>

namespace Font {

    static bool ClassDefTable_ParseFormat1(const u8* tableData, u32 tableSize, u16 numGlyphs, ClassDefTable* outTable) {
        static constexpr u32 kHeaderSize = 6;

        if(tableSize < kHeaderSize) {
            std::printf("Font ClassDef format 1 error: table is too small.\n");
            return false;
        }

        const u16 startGlyphId = ReadBigEndian16(tableData + 2);
        const u16 glyphCount = ReadBigEndian16(tableData + 4);
        const u64 requiredSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(glyphCount) * 2ull;

        if(requiredSize > tableSize) {
            std::printf("Font ClassDef format 1 error: class array extends beyond table bounds.\n");
            return false;
        }

        if(static_cast<u32>(startGlyphId) + static_cast<u32>(glyphCount) > numGlyphs) {
            std::printf("Font ClassDef format 1 error: glyph range exceeds font glyph count.\n");
            return false;
        }

        outTable->classes.resize(glyphCount);

        for(u32 index = 0; index < glyphCount; ++index) {
            GlyphClassRecord record = {};

            record.glyphId = static_cast<u16>(startGlyphId + index);
            record.classId = ReadBigEndian16(tableData + kHeaderSize + index * 2u);

            outTable->classes[index] = record;
        }

        return true;
    }

    static bool ClassDefTable_ParseFormat2(const u8* tableData, u32 tableSize, u16 numGlyphs, ClassDefTable* outTable) {
        static constexpr u32 kHeaderSize = 4;
        static constexpr u32 kRangeRecordSize = 6;

        if(tableSize < kHeaderSize) {
            std::printf("Font ClassDef format 2 error: table is too small.\n");
            return false;
        }

        const u16 rangeCount = ReadBigEndian16(tableData + 2);
        const u64 requiredSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(rangeCount) * kRangeRecordSize;

        if(requiredSize > tableSize) {
            std::printf("Font ClassDef format 2 error: range records extend beyond table bounds.\n");
            return false;
        }

        u32 totalGlyphCount = 0;
        u16 previousEndGlyphId = 0;
        bool hasPreviousRange = false;

        for(u32 rangeIndex = 0; rangeIndex < rangeCount; ++rangeIndex) {
            const u8* rangeData = tableData + kHeaderSize + rangeIndex * kRangeRecordSize;

            const u16 startGlyphId = ReadBigEndian16(rangeData + 0);
            const u16 endGlyphId = ReadBigEndian16(rangeData + 2);

            if(startGlyphId > endGlyphId) {
                std::printf("Font ClassDef format 2 error: range %u has start > end.\n", rangeIndex);
                return false;
            }

            if(endGlyphId >= numGlyphs) {
                std::printf("Font ClassDef format 2 error: range %u exceeds font glyph count.\n", rangeIndex);
                return false;
            }

            if(hasPreviousRange && startGlyphId <= previousEndGlyphId) {
                std::printf("Font ClassDef format 2 error: ranges overlap or are unsorted.\n");
                return false;
            }

            totalGlyphCount += static_cast<u32>(endGlyphId - startGlyphId) + 1u;
            previousEndGlyphId = endGlyphId;
            hasPreviousRange = true;
        }

        outTable->classes.resize(totalGlyphCount);

        u32 writeIndex = 0;

        for(u32 rangeIndex = 0; rangeIndex < rangeCount; ++rangeIndex) {
            const u8* rangeData = tableData + kHeaderSize + rangeIndex * kRangeRecordSize;

            const u16 startGlyphId = ReadBigEndian16(rangeData + 0);
            const u16 endGlyphId = ReadBigEndian16(rangeData + 2);
            const u16 classId = ReadBigEndian16(rangeData + 4);

            for(u32 glyphId = startGlyphId; glyphId <= endGlyphId; ++glyphId) {
                GlyphClassRecord record = {};

                record.glyphId = static_cast<u16>(glyphId);
                record.classId = classId;

                outTable->classes[writeIndex++] = record;
            }
        }

        return true;
    }

    u16 ClassDefTable_GetClass(const ClassDefTable& table, u16 glyphId) {
        for(u32 index = 0; index < table.classes.size(); ++index) {
            const GlyphClassRecord& record = table.classes[index];

            if(record.glyphId == glyphId) {
                return record.classId;
            }
        }

        return 0;
    }

    bool ClassDefTable_Parse(const u8* tableData, u32 tableSize, u16 numGlyphs, ClassDefTable* outTable) {
        if(tableData == nullptr || outTable == nullptr) {
            return false;
        }

        *outTable = {};

        if(tableSize < 2) {
            std::printf("Font ClassDef error: table is too small to contain a format.\n");
            return false;
        }

        const u16 format = ReadBigEndian16(tableData);

        switch(format) {
            case 1:
                return ClassDefTable_ParseFormat1(tableData, tableSize, numGlyphs, outTable);

            case 2:
                return ClassDefTable_ParseFormat2(tableData, tableSize, numGlyphs, outTable);

            default:
                std::printf("Font ClassDef error: unsupported format %u.\n", format);

                return false;
        }
    }
}