#include "coverage_table.h"

#include <font_endian.h>

namespace Font {

    static bool CoverageTable_ParseFormat1(const u8* tableData, u32 tableSize, u16 numGlyphs, CoverageTable* outTable) {
        static constexpr u32 kHeaderSize = 4;

        if(tableSize < kHeaderSize) {
            std::printf("Font Coverage format 1 error: table is too small.\n");
            return false;
        }

        const u16 glyphCount = ReadBigEndian16(tableData + 2);

        const u64 requiredSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(glyphCount) * 2ull;

        if(requiredSize > tableSize) {
            std::printf("Font Coverage format 1 error: glyph array extends beyond table bounds.\n");
            return false;
        }

        outTable->glyphs.resize(glyphCount);

        u16 previousGlyph = 0;
        bool hasPreviousGlyph = false;

        for(u32 index = 0; index < glyphCount; ++index) {
            const u16 glyphId = ReadBigEndian16(tableData + kHeaderSize + index * 2u);

            if(glyphId >= numGlyphs) {
                std::printf("Font Coverage format 1 error: glyph %u exceeds font glyph count.\n", glyphId);
                return false;
            }

            if(hasPreviousGlyph && glyphId <= previousGlyph) {
                std::printf("Font Coverage format 1 error: glyph array is not strictly increasing.\n");
                return false;
            }

            outTable->glyphs[index] = glyphId;

            previousGlyph = glyphId;
            hasPreviousGlyph = true;
        }

        return true;
    }

    static bool CoverageTable_ParseFormat2(const u8* tableData, u32 tableSize, u16 numGlyphs, CoverageTable* outTable) {
        static constexpr u32 kHeaderSize = 4;
        static constexpr u32 kRangeRecordSize = 6;

        if(tableSize < kHeaderSize) {
            std::printf("Font Coverage format 2 error: table is too small.\n");
            return false;
        }

        const u16 rangeCount = ReadBigEndian16(tableData + 2);
        const u64 requiredSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(rangeCount) * kRangeRecordSize;

        if(requiredSize > tableSize) {
            std::printf("Font Coverage format 2 error: range records extend beyond table bounds.\n");
            return false;
        }

        u32 totalGlyphCount = 0;
        u16 previousEndGlyphId = 0;
        bool hasPreviousRange = false;

        for(u32 rangeIndex = 0; rangeIndex < rangeCount; ++rangeIndex) {
            const u8* rangeData = tableData + kHeaderSize + rangeIndex * kRangeRecordSize;

            const u16 startGlyphId = ReadBigEndian16(rangeData + 0);
            const u16 endGlyphId = ReadBigEndian16(rangeData + 2);
            const u16 startCoverageIndex = ReadBigEndian16(rangeData + 4);

            if(startGlyphId > endGlyphId) {
                std::printf("Font Coverage format 2 error: range %u has start > end.\n", rangeIndex);
                return false;
            }

            if(endGlyphId >= numGlyphs) {
                std::printf("Font Coverage format 2 error: range %u exceeds font glyph count.\n", rangeIndex);
                return false;
            }

            if(hasPreviousRange && startGlyphId <= previousEndGlyphId) {
                std::printf("Font Coverage format 2 error: ranges overlap or are unsorted.\n");
                return false;
            }

            if(startCoverageIndex != totalGlyphCount) {
                std::printf(
                    "Font Coverage format 2 error: range %u has unexpected startCoverageIndex %u; expected %u.\n",
                    rangeIndex,
                    startCoverageIndex,
                    totalGlyphCount);

                return false;
            }

            totalGlyphCount += static_cast<u32>(endGlyphId - startGlyphId) + 1u;
            previousEndGlyphId = endGlyphId;
            hasPreviousRange = true;
        }

        outTable->glyphs.resize(totalGlyphCount);

        u32 writeIndex = 0;

        for(u32 rangeIndex = 0; rangeIndex < rangeCount; ++rangeIndex) {
            const u8* rangeData = tableData + kHeaderSize + rangeIndex * kRangeRecordSize;

            const u16 startGlyphId = ReadBigEndian16(rangeData + 0);
            const u16 endGlyphId = ReadBigEndian16(rangeData + 2);

            for(u32 glyphId = startGlyphId; glyphId <= endGlyphId; ++glyphId) {
                outTable->glyphs[writeIndex++] = static_cast<u16>(glyphId);
            }
        }

        return true;
    }

    bool CoverageTable_Parse(const u8* tableData, u32 tableSize, u16 numGlyphs, CoverageTable* outTable) {
        if(tableData == nullptr || outTable == nullptr) {
            return false;
        }

        *outTable = {};

        if(tableSize < 2) {
            std::printf("Font Coverage error: table is too small to contain a format.\n");
            return false;
        }

        const u16 format = ReadBigEndian16(tableData);

        switch(format) {
            case 1:
                return CoverageTable_ParseFormat1(tableData, tableSize, numGlyphs, outTable);

            case 2:
                return CoverageTable_ParseFormat2(tableData, tableSize, numGlyphs, outTable);

            default:
                std::printf("Font Coverage error: unsupported format %u.\n", format);
                return false;
        }
    }
}