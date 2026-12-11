#include "gsub_table.h"

#include <font_endian.h>
#include <coverage_table.h>

#include <cstdio>
#include <utility>
#include <cstring>

namespace Font {

    // Type 1

    static bool GsubExtensionSubtable_Parse(const u8* tableData, u32 tableSize, u16* outLookupType, u32* outExtensionOffset) {
        if(tableData == nullptr || outLookupType == nullptr || outExtensionOffset == nullptr) {
            return false;
        }

        static constexpr u32 kHeaderSize = 8;

        if(tableSize < kHeaderSize) {
            std::printf("Font GSUB ExtensionSubtable error: table is too small.\n");
            return false;
        }

        const u16 format = ReadBigEndian16(tableData + 0);
        const u16 extensionLookupType = ReadBigEndian16(tableData + 2);
        const u32 extensionOffset = ReadBigEndian32(tableData + 4);

        if(format != 1) {
            std::printf("Font GSUB ExtensionSubtable error: unsupported format %u.\n", format);
            return false;
        }

        if(extensionLookupType < 1 || extensionLookupType > 8 || extensionLookupType == 7) {
            std::printf("Font GSUB ExtensionSubtable error: invalid extension lookup type %u.\n", extensionLookupType);
            return false;
        }

        if(extensionOffset == 0 || extensionOffset >= tableSize) {
            std::printf("Font GSUB ExtensionSubtable error: extension offset %u lies outside the subtable bounds.\n", extensionOffset);
            return false;
        }

        *outLookupType = extensionLookupType;
        *outExtensionOffset = extensionOffset;

        return true;
    }

    static bool GsubSingleSubtable_ParseFormat1(const u8* tableData, u32 tableSize, u16 numGlyphs, GsubSingleSubtable* outTable) {
        static constexpr u32 kHeaderSize = 6;

        if(tableSize < kHeaderSize) {
            std::printf("Font GSUB SingleSubst format 1 error: table is too small.\n");
            return false;
        }

        const u16 coverageOffset = ReadBigEndian16(tableData + 2);
        const i16 deltaGlyphId = ReadSignedBigEndian16(tableData + 4);

        if(coverageOffset == 0 || coverageOffset >= tableSize) {
            std::printf("Font GSUB SingleSubst format 1 error: invalid Coverage offset.\n");
            return false;
        }

        CoverageTable coverage = {};

        if(!CoverageTable_Parse(tableData + coverageOffset, tableSize - coverageOffset, numGlyphs, &coverage)) {
            std::printf("Font GSUB SingleSubst format 1 error: failed to parse Coverage table.\n");
            return false;
        }

        GsubSingleSubtable table = {};

        table.substitutions.resize(coverage.glyphs.size());

        for(u32 index = 0; index < coverage.glyphs.size(); ++index) {
            const u16 inputGlyph = coverage.glyphs[index];

            const i32 adjustedGlyph = static_cast<i32>(inputGlyph) + static_cast<i32>(deltaGlyphId);
            const u16 substituteGlyph = static_cast<u16>(static_cast<u32>(adjustedGlyph) & 0xFFFFu);

            if(substituteGlyph >= numGlyphs) {
                std::printf("Font GSUB SingleSubst format 1 error: invalid substitute glyph %u.\n", substituteGlyph);
                return false;
            }

            GsubSingleSubstitution& substitution = table.substitutions[index];
            substitution.inputGlyph = inputGlyph;
            substitution.substituteGlyph = substituteGlyph;
        }

        *outTable = std::move(table);
        return true;
    }

    static bool GsubSingleSubtable_ParseFormat2(const u8* tableData, u32 tableSize, u16 numGlyphs, GsubSingleSubtable* outTable) {
        static constexpr u32 kHeaderSize = 6;

        if(tableSize < kHeaderSize) {
            std::printf("Font GSUB SingleSubst format 2 error: table is too small.\n");
            return false;
        }

        const u16 coverageOffset = ReadBigEndian16(tableData + 2);
        const u16 glyphCount = ReadBigEndian16(tableData + 4);

        const u64 requiredSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(glyphCount) * 2ull;

        if(requiredSize > tableSize) {
            std::printf("Font GSUB SingleSubst format 2 error: substitute glyph array extends beyond table bounds.\n");
            return false;
        }

        if(coverageOffset == 0 || coverageOffset >= tableSize) {
            std::printf("Font GSUB SingleSubst format 2 error: invalid Coverage offset.\n");
            return false;
        }

        CoverageTable coverage = {};

        if(!CoverageTable_Parse(tableData + coverageOffset, tableSize - coverageOffset, numGlyphs, &coverage)) {
            std::printf("Font GSUB SingleSubst format 2 error: failed to parse Coverage table.\n");
            return false;
        }

        if(coverage.glyphs.size() != glyphCount) {
            std::printf(
                "Font GSUB SingleSubst format 2 error: Coverage contains %llu glyphs, but table declares %u substitutes.\n",
                static_cast<unsigned long long>(coverage.glyphs.size()),
                glyphCount);

            return false;
        }

        GsubSingleSubtable table = {};

        table.substitutions.resize(glyphCount);

        for(u32 index = 0; index < glyphCount; ++index) {
            const u16 substituteGlyph = ReadBigEndian16(tableData + kHeaderSize + index * 2u);

            if(substituteGlyph >= numGlyphs) {
                std::printf("Font GSUB SingleSubst format 2 error: substitute glyph %u exceeds font glyph count.\n", substituteGlyph);
                return false;
            }

            GsubSingleSubstitution& substitution = table.substitutions[index];
            substitution.inputGlyph = coverage.glyphs[index];
            substitution.substituteGlyph = substituteGlyph;
        }

        *outTable = std::move(table);
        return true;
    }

    static bool GsubSingleSubtable_Parse(const u8* tableData, u32 tableSize, u16 numGlyphs, GsubSingleSubtable* outTable) {
        if(tableData == nullptr || outTable == nullptr) {
            return false;
        }

        *outTable = {};

        if(tableSize < 2) {
            std::printf("Font GSUB SingleSubst error: table is too small to contain a format.\n");
            return false;
        }

        const u16 format = ReadBigEndian16(tableData + 0);

        switch(format) {
            case 1:
                return GsubSingleSubtable_ParseFormat1(tableData, tableSize, numGlyphs, outTable);

            case 2:
                return GsubSingleSubtable_ParseFormat2(tableData, tableSize, numGlyphs, outTable);

            default:
                std::printf("Font GSUB SingleSubst error: unsupported format %u.\n", format);
                return false;
        }
    }

    // Type 2

    static bool GsubMultipleSequence_Parse(const u8* tableData, u32 tableSize, u16 numGlyphs, Container::Array<u16>* outGlyphs) {
        if(tableData == nullptr || outGlyphs == nullptr) {
            return false;
        }

        *outGlyphs = {};

        static constexpr u32 kHeaderSize = 2;

        if(tableSize < kHeaderSize) {
            std::printf("Font GSUB MultipleSubst Sequence error: table is too small.\n");
            return false;
        }

        const u16 glyphCount = ReadBigEndian16(tableData + 0);

        if(glyphCount == 0) {
            std::printf("Font GSUB MultipleSubst Sequence error: sequence contains no substitute glyphs.\n");
            return false;
        }

        const u64 requiredSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(glyphCount) * 2ull;

        if(requiredSize > tableSize) {
            std::printf("Font GSUB MultipleSubst Sequence error: substitute glyph array extends beyond table bounds.\n");
            return false;
        }

        Container::Array<u16> glyphs = {};
        glyphs.resize(glyphCount);

        for(u32 index = 0; index < glyphCount; ++index) {
            const u16 glyph = ReadBigEndian16(tableData + kHeaderSize + index * 2u);

            if(glyph >= numGlyphs) {
                std::printf("Font GSUB MultipleSubst Sequence error: substitute glyph %u exceeds font glyph count.\n", glyph);
                return false;
            }

            glyphs[index] = glyph;
        }

        *outGlyphs = std::move(glyphs);
        return true;
    }

    static bool GsubMultipleSubtable_ParseFormat1(const u8* tableData, u32 tableSize, u16 numGlyphs, GsubMultipleSubtable* outTable) {
        static constexpr u32 kHeaderSize = 6;

        if(tableSize < kHeaderSize) {
            std::printf("Font GSUB MultipleSubst format 1 error: table is too small.\n");
            return false;
        }

        const u16 coverageOffset = ReadBigEndian16(tableData + 2);
        const u16 sequenceCount = ReadBigEndian16(tableData + 4);

        const u64 requiredSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(sequenceCount) * 2ull;

        if(requiredSize > tableSize) {
            std::printf("Font GSUB MultipleSubst format 1 error: sequence offset array extends beyond table bounds.\n");
            return false;
        }

        if(coverageOffset == 0 || coverageOffset >= tableSize) {
            std::printf("Font GSUB MultipleSubst format 1 error: invalid Coverage offset.\n");
            return false;
        }

        CoverageTable coverage = {};

        if(!CoverageTable_Parse(tableData + coverageOffset, tableSize - coverageOffset, numGlyphs, &coverage)) {
            std::printf("Font GSUB MultipleSubst format 1 error: failed to parse Coverage table.\n");
            return false;
        }

        if(coverage.glyphs.size() != sequenceCount) {
            std::printf(
                "Font GSUB MultipleSubst format 1 error: Coverage contains %llu glyphs, but table declares %u sequences.\n",
                static_cast<unsigned long long>(coverage.glyphs.size()),
                sequenceCount);

            return false;
        }

        GsubMultipleSubtable table = {};
        table.substitutions.resize(sequenceCount);

        for(u32 index = 0; index < sequenceCount; ++index) {
            const u16 sequenceOffset = ReadBigEndian16(tableData + kHeaderSize + index * 2u);

            if(sequenceOffset == 0 || sequenceOffset >= tableSize) {
                std::printf(
                    "Font GSUB MultipleSubst format 1 error: sequence %u has invalid offset %u.\n",
                    index,
                    sequenceOffset);

                return false;
            }

            GsubMultipleSubstitution& substitution = table.substitutions[index];
            substitution.inputGlyph = coverage.glyphs[index];

            if(!GsubMultipleSequence_Parse(tableData + sequenceOffset, tableSize - sequenceOffset, numGlyphs, &substitution.substituteGlyphs)) {
                std::printf("Font GSUB MultipleSubst format 1 error: failed to parse sequence %u.\n", index);
                return false;
            }
        }

        *outTable = std::move(table);
        return true;
    }    

    static bool GsubMultipleSubtable_Parse(const u8* tableData, u32 tableSize, u16 numGlyphs, GsubMultipleSubtable* outTable) {
        if(tableData == nullptr || outTable == nullptr) {
            return false;
        }

        *outTable = {};

        if(tableSize < 2) {
            std::printf("Font GSUB MultipleSubst error: table is too small to contain a format.\n");
            return false;
        }

        const u16 format = ReadBigEndian16(tableData + 0);

        switch(format) {
            case 1:
                return GsubMultipleSubtable_ParseFormat1(tableData, tableSize, numGlyphs, outTable);

            default:
                std::printf("Font GSUB MultipleSubst error: unsupported format %u.\n", format);
                return false;
        }
    }

    // Type 3

    static bool GsubAlternateSet_Parse(const u8* tableData, u32 tableSize, u16 numGlyphs, Container::Array<u16>* outGlyphs) {
        if(tableData == nullptr || outGlyphs == nullptr) {
            return false;
        }

        *outGlyphs = {};

        static constexpr u32 kHeaderSize = 2;

        if(tableSize < kHeaderSize) {
            std::printf("Font GSUB AlternateSubst AlternateSet error: table is too small.\n");
            return false;
        }

        const u16 glyphCount = ReadBigEndian16(tableData + 0);

        if(glyphCount == 0) {
            std::printf("Font GSUB AlternateSubst AlternateSet error: alternate set contains no glyphs.\n");
            return false;
        }

        const u64 requiredSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(glyphCount) * 2ull;

        if(requiredSize > tableSize) {
            std::printf("Font GSUB AlternateSubst AlternateSet error: alternate glyph array extends beyond table bounds.\n");
            return false;
        }

        Container::Array<u16> glyphs = {};
        glyphs.resize(glyphCount);

        for(u32 index = 0; index < glyphCount; ++index) {
            const u16 glyph = ReadBigEndian16(tableData + kHeaderSize + index * 2u);

            if(glyph >= numGlyphs) {
                std::printf("Font GSUB AlternateSubst AlternateSet error: alternate glyph %u exceeds font glyph count.\n", glyph);
                return false;
            }

            glyphs[index] = glyph;
        }

        *outGlyphs = std::move(glyphs);
        return true;
    }

    static bool GsubAlternateSubtable_ParseFormat1(const u8* tableData, u32 tableSize, u16 numGlyphs, GsubAlternateSubtable* outTable) {
        static constexpr u32 kHeaderSize = 6;

        if(tableSize < kHeaderSize) {
            std::printf("Font GSUB AlternateSubst format 1 error: table is too small.\n");
            return false;
        }

        const u16 coverageOffset = ReadBigEndian16(tableData + 2);
        const u16 alternateSetCount = ReadBigEndian16(tableData + 4);
        const u64 requiredSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(alternateSetCount) * 2ull;

        if(requiredSize > tableSize) {
            std::printf("Font GSUB AlternateSubst format 1 error: alternate set offset array extends beyond table bounds.\n");
            return false;
        }

        if(coverageOffset == 0 || coverageOffset >= tableSize) {
            std::printf("Font GSUB AlternateSubst format 1 error: invalid Coverage offset.\n");
            return false;
        }

        CoverageTable coverage = {};

        if(!CoverageTable_Parse(tableData + coverageOffset, tableSize - coverageOffset, numGlyphs, &coverage)) {
            std::printf("Font GSUB AlternateSubst format 1 error: failed to parse Coverage table.\n");
            return false;
        }

        if(coverage.glyphs.size() != alternateSetCount) {
            std::printf(
                "Font GSUB AlternateSubst format 1 error: Coverage contains %llu glyphs, but table declares %u alternate sets.\n",
                static_cast<unsigned long long>(coverage.glyphs.size()),
                alternateSetCount);

            return false;
        }

        GsubAlternateSubtable table = {};
        table.substitutions.resize(alternateSetCount);

        for(u32 index = 0; index < alternateSetCount; ++index) {
            const u16 alternateSetOffset = ReadBigEndian16(tableData + kHeaderSize + index * 2u);

            if(alternateSetOffset == 0 || alternateSetOffset >= tableSize) {
                std::printf(
                    "Font GSUB AlternateSubst format 1 error: alternate set %u has invalid offset %u.\n",
                    index,
                    alternateSetOffset);

                return false;
            }

            GsubAlternateSubstitution& substitution = table.substitutions[index];

            substitution.inputGlyph = coverage.glyphs[index];

            if(!GsubAlternateSet_Parse(tableData + alternateSetOffset, tableSize - alternateSetOffset, numGlyphs, &substitution.alternateGlyphs)) {
                std::printf("Font GSUB AlternateSubst format 1 error: failed to parse alternate set %u.\n", index);
                return false;
            }
        }

        *outTable = std::move(table);
        return true;
    }

    static bool GsubAlternateSubtable_Parse(const u8* tableData, u32 tableSize, u16 numGlyphs, GsubAlternateSubtable* outTable) {
        if(tableData == nullptr || outTable == nullptr) {
            return false;
        }

        *outTable = {};

        if(tableSize < 2) {
            std::printf("Font GSUB AlternateSubst error: table is too small to contain a format.\n");
            return false;
        }

        const u16 format = ReadBigEndian16(tableData);

        switch(format) {
            case 1:
                return GsubAlternateSubtable_ParseFormat1(tableData, tableSize, numGlyphs, outTable);

            default:
                std::printf("Font GSUB AlternateSubst error: unsupported format %u.\n", format);
                return false;
        }
    }

    // Type 4

    static bool GsubLigature_Parse(const u8* tableData, u32 tableSize, u16 firstGlyph, u16 numGlyphs, GsubLigatureSubstitution* outSubstitution) {
        if(tableData == nullptr || outSubstitution == nullptr) {
            return false;
        }

        *outSubstitution = {};

        static constexpr u32 kHeaderSize = 4;

        if(tableSize < kHeaderSize) {
            std::printf("Font GSUB LigatureSubst Ligature error: table is too small.\n");
            return false;
        }

        const u16 ligatureGlyph = ReadBigEndian16(tableData + 0);
        const u16 componentCount = ReadBigEndian16(tableData + 2);

        if(ligatureGlyph >= numGlyphs) {
            std::printf("Font GSUB LigatureSubst Ligature error: ligature glyph %u exceeds font glyph count.\n", ligatureGlyph);
            return false;
        }

        //
        // componentCount includes the first glyph supplied
        // by the parent Coverage table.
        //
        if(componentCount == 0) {
            std::printf("Font GSUB LigatureSubst Ligature error: component count cannot be zero.\n");
            return false;
        }

        const u32 storedComponentCount = static_cast<u32>(componentCount) - 1u;
        const u64 requiredSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(storedComponentCount) * 2ull;

        if(requiredSize > tableSize) {
            std::printf("Font GSUB LigatureSubst Ligature error: component glyph array extends beyond table bounds.\n");
            return false;
        }

        GsubLigatureSubstitution substitution = {};
        substitution.ligatureGlyph = ligatureGlyph;

        //
        // Normalize the serialized representation by storing
        // the Coverage glyph as component zero.
        //
        substitution.inputGlyphs.resize(componentCount);
        substitution.inputGlyphs[0] = firstGlyph;

        for(u32 index = 0; index < storedComponentCount; ++index) {
            const u16 glyph = ReadBigEndian16(tableData + kHeaderSize + index * 2u);

            if(glyph >= numGlyphs) {
                std::printf("Font GSUB LigatureSubst Ligature error: component glyph %u exceeds font glyph count.\n", glyph);
                return false;
            }

            substitution.inputGlyphs[index + 1] = glyph;
        }

        *outSubstitution = std::move(substitution);
        return true;
    }

    static bool GsubLigatureSet_Parse(const u8* tableData, u32 tableSize, u16 firstGlyph, u16 numGlyphs, Container::Array<GsubLigatureSubstitution>* outSubstitutions) {
        if(tableData == nullptr || outSubstitutions == nullptr) {
            return false;
        }

        static constexpr u32 kHeaderSize = 2;

        if(tableSize < kHeaderSize) {
            std::printf("Font GSUB LigatureSubst LigatureSet error: table is too small.\n");
            return false;
        }

        const u16 ligatureCount = ReadBigEndian16(tableData + 0);

        if(ligatureCount == 0) {
            std::printf("Font GSUB LigatureSubst LigatureSet error: ligature set contains no ligatures.\n");
            return false;
        }

        const u64 requiredSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(ligatureCount) * 2ull;

        if(requiredSize > tableSize) {
            std::printf("Font GSUB LigatureSubst LigatureSet error: ligature offset array extends beyond table bounds.\n");
            return false;
        }

        for(u32 index = 0; index < ligatureCount; ++index) {
            const u16 ligatureOffset = ReadBigEndian16(tableData + kHeaderSize + index * 2u);

            if(ligatureOffset == 0 || ligatureOffset >= tableSize) {
                std::printf(
                    "Font GSUB LigatureSubst LigatureSet error: ligature %u has invalid offset %u.\n",
                    index,
                    ligatureOffset);

                return false;
            }

            GsubLigatureSubstitution substitution = {};

            if(!GsubLigature_Parse(tableData + ligatureOffset, tableSize - ligatureOffset, firstGlyph, numGlyphs, &substitution)) {
                std::printf("Font GSUB LigatureSubst LigatureSet error: failed to parse ligature %u.\n", index);
                return false;
            }

            outSubstitutions->push_back(std::move(substitution));
        }

        return true;
    }

    static bool GsubLigatureSubtable_ParseFormat1(const u8* tableData, u32 tableSize, u16 numGlyphs, GsubLigatureSubtable* outTable) {
        static constexpr u32 kHeaderSize = 6;

        if(tableSize < kHeaderSize) {
            std::printf("Font GSUB LigatureSubst format 1 error: table is too small.\n");
            return false;
        }

        const u16 coverageOffset = ReadBigEndian16(tableData + 2);
        const u16 ligatureSetCount = ReadBigEndian16(tableData + 4);
        const u64 requiredSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(ligatureSetCount) * 2ull;

        if(requiredSize > tableSize) {
            std::printf("Font GSUB LigatureSubst format 1 error: ligature set offset array extends beyond table bounds.\n");
            return false;
        }

        if(coverageOffset == 0 || coverageOffset >= tableSize) {
            std::printf("Font GSUB LigatureSubst format 1 error: invalid Coverage offset.\n");
            return false;
        }

        CoverageTable coverage = {};

        if(!CoverageTable_Parse(tableData + coverageOffset, tableSize - coverageOffset, numGlyphs, &coverage)) {
            std::printf("Font GSUB LigatureSubst format 1 error: failed to parse Coverage table.\n");
            return false;
        }

        if(coverage.glyphs.size() != ligatureSetCount) {
            std::printf(
                "Font GSUB LigatureSubst format 1 error: Coverage contains %llu glyphs, but table declares %u ligature sets.\n",
                static_cast<unsigned long long>(coverage.glyphs.size()),
                ligatureSetCount);

            return false;
        }

        GsubLigatureSubtable table = {};

        for(u32 index = 0; index < ligatureSetCount; ++index) {
            const u16 ligatureSetOffset = ReadBigEndian16(tableData + kHeaderSize + index * 2u);

            if(ligatureSetOffset == 0 || ligatureSetOffset >= tableSize) {
                std::printf("Font GSUB LigatureSubst format 1 error: ligature set %u has invalid offset %u.\n", index, ligatureSetOffset);
                return false;
            }

            if(!GsubLigatureSet_Parse(tableData + ligatureSetOffset, tableSize - ligatureSetOffset, coverage.glyphs[index], numGlyphs, &table.substitutions)) {
                std::printf("Font GSUB LigatureSubst format 1 error: failed to parse ligature set %u.\n", index);
                return false;
            }
        }

        *outTable = std::move(table);
        return true;
    }

    static bool GsubLigatureSubtable_Parse(const u8* tableData, u32 tableSize, u16 numGlyphs, GsubLigatureSubtable* outTable) {
        if(tableData == nullptr || outTable == nullptr) {
            return false;
        }

        *outTable = {};

        if(tableSize < 2) {
            std::printf("Font GSUB LigatureSubst error: table is too small to contain a format.\n");
            return false;
        }

        const u16 format = ReadBigEndian16(tableData + 0);

        switch(format) {
            case 1:
                return GsubLigatureSubtable_ParseFormat1(tableData, tableSize, numGlyphs, outTable);

            default:
                std::printf("Font GSUB LigatureSubst error: unsupported format %u.\n", format);
                return false;
        }
    }

    // Type 5

    static bool GsubContextRule_Parse(const u8* tableData, u32 tableSize, u16 firstGlyph, u16 numGlyphs, u16 lookupCount, GsubContextRule* outRule) {
        if(tableData == nullptr || outRule == nullptr) {
            return false;
        }

        *outRule = {};

        constexpr u32 kHeaderSize = 4;

        if(tableSize < kHeaderSize) {
            std::printf("Font GSUB ContextSubst SequenceRule error: table is too small.\n");
            return false;
        }

        if(firstGlyph >= numGlyphs) {
            std::printf("Font GSUB ContextSubst SequenceRule error: first glyph %u exceeds font glyph count.\n", firstGlyph);
            return false;
        }

        const u16 glyphCount = ReadBigEndian16(tableData + 0);
        const u16 seqLookupCount = ReadBigEndian16(tableData + 2);

        if(glyphCount == 0) {
            std::printf("Font GSUB ContextSubst SequenceRule error: glyph count cannot be zero.\n");
            return false;
        }

        const u32 storedGlyphCount = static_cast<u32>(glyphCount) - 1u;
        const u64 inputBytes = static_cast<u64>(storedGlyphCount) * 2ull;
        const u64 lookupRecordBytes = static_cast<u64>(seqLookupCount) * 4ull;
        const u64 requiredSize = static_cast<u64>(kHeaderSize) + inputBytes + lookupRecordBytes;

        if(requiredSize > tableSize) {
            std::printf("Font GSUB ContextSubst SequenceRule error: rule data extends beyond table bounds.\n");
            return false;
        }

        GsubContextRule rule = {};

        rule.inputGlyphs.resize(glyphCount);
        rule.inputGlyphs[0] = firstGlyph;

        u32 offset = kHeaderSize;

        for(u32 glyphIndex = 0; glyphIndex < storedGlyphCount; ++glyphIndex) {
            const u16 glyph = ReadBigEndian16(tableData + offset);

            if(glyph >= numGlyphs) {
                std::printf("Font GSUB ContextSubst SequenceRule error: input glyph %u exceeds font glyph count.\n", glyph);
                return false;
            }

            rule.inputGlyphs[glyphIndex + 1] = glyph;
            offset += 2;
        }

        rule.lookupRecords.resize(seqLookupCount);

        for(u32 recordIndex = 0; recordIndex < seqLookupCount; ++recordIndex) {
            SequenceLookupRecord record = {};

            record.sequenceIndex = ReadBigEndian16(tableData + offset + 0);
            record.lookupListIndex = ReadBigEndian16(tableData + offset + 2);

            if(record.sequenceIndex >= glyphCount) {
                std::printf(
                    "Font GSUB ContextSubst SequenceRule error: sequence index %u exceeds input glyph count %u.\n",
                    record.sequenceIndex,
                    glyphCount);
                return false;
            }

            if(record.lookupListIndex >= lookupCount) {
                std::printf(
                    "Font GSUB ContextSubst SequenceRule error: lookup index %u exceeds LookupList count %u.\n",
                    record.lookupListIndex,
                    lookupCount);
                return false;
            }

            rule.lookupRecords[recordIndex] = record;
            offset += 4;
        }

        *outRule = std::move(rule);
        return true;
    }

    static bool GsubContextRuleSet_Parse(const u8* tableData, u32 tableSize, u16 firstGlyph, u16 numGlyphs, u16 lookupCount, Container::Array<GsubContextRule>* outRules) {
        if(tableData == nullptr || outRules == nullptr) {
            return false;
        }

        constexpr u32 kHeaderSize = 2;

        if(tableSize < kHeaderSize) {
            std::printf("Font GSUB ContextSubst SequenceRuleSet error: table is too small.\n");
            return false;
        }

        const u16 seqRuleCount = ReadBigEndian16(tableData + 0);

        const u64 offsetArraySize = static_cast<u64>(seqRuleCount) * 2ull;

        const u64 requiredSize = static_cast<u64>(kHeaderSize) + offsetArraySize;

        if(requiredSize > tableSize) {
            std::printf("Font GSUB ContextSubst SequenceRuleSet error: sequence rule offset array extends beyond table bounds.\n");
            return false;
        }

        for(u32 ruleIndex = 0; ruleIndex < seqRuleCount; ++ruleIndex) {
            const u16 ruleOffset = ReadBigEndian16(tableData + kHeaderSize + ruleIndex * 2u);

            if(ruleOffset == 0 || ruleOffset >= tableSize) {
                std::printf(
                    "Font GSUB ContextSubst SequenceRuleSet error: sequence rule %u has invalid offset %u.\n",
                    ruleIndex,
                    ruleOffset);
                return false;
            }

            GsubContextRule rule = {};

            if(!GsubContextRule_Parse(tableData + ruleOffset, tableSize - ruleOffset, firstGlyph, numGlyphs, lookupCount, &rule)) {
                std::printf("Font GSUB ContextSubst SequenceRuleSet error: failed to parse sequence rule %u.\n", ruleIndex);
                return false;
            }

            outRules->push_back(std::move(rule));
        }

        return true;
    }

    static bool GsubContextSubtable_ParseFormat1(const u8* tableData, u32 tableSize, u16 numGlyphs, u16 lookupCount, GsubContextSubtable* outTable) {
        if(tableData == nullptr || outTable == nullptr) {
            return false;
        }

        constexpr u32 kHeaderSize = 6;

        if(tableSize < kHeaderSize) {
            std::printf("Font GSUB ContextSubst format 1 error: table is too small.\n");
            return false;
        }

        const u16 coverageOffset = ReadBigEndian16(tableData + 2);
        const u16 seqRuleSetCount = ReadBigEndian16(tableData + 4);
        const u64 offsetArraySize = static_cast<u64>(seqRuleSetCount) * 2ull;
        const u64 requiredSize = static_cast<u64>(kHeaderSize) + offsetArraySize;

        if(requiredSize > tableSize) {
            std::printf("Font GSUB ContextSubst format 1 error: sequence rule set offset array extends beyond table bounds.\n");
            return false;
        }

        if(coverageOffset == 0 || coverageOffset >= tableSize) {
            std::printf("Font GSUB ContextSubst format 1 error: invalid Coverage offset %u.\n", coverageOffset);
            return false;
        }

        CoverageTable coverage = {};

        if(!CoverageTable_Parse(tableData + coverageOffset, tableSize - coverageOffset, numGlyphs, &coverage)) {
            std::printf("Font GSUB ContextSubst format 1 error: failed to parse Coverage table.\n");
            return false;
        }

        GsubContextSubtable table = {};

        if(coverage.glyphs.size() != seqRuleSetCount) {
            std::printf("Font GSUB ContextSubst format 1 error: Coverage and RuleSet counts differ.\n");
            return false;
        }

        const u32 ruleSetCount = seqRuleSetCount;

        for(u32 setIndex = 0; setIndex < ruleSetCount; ++setIndex) {
            const u16 ruleSetOffset = ReadBigEndian16(tableData + kHeaderSize + setIndex * 2u);

            if(ruleSetOffset == 0) {
                continue;
            }

            if(ruleSetOffset >= tableSize) {
                std::printf("Font GSUB ContextSubst format 1 error: sequence rule set %u has invalid offset %u.\n", setIndex, ruleSetOffset);
                return false;
            }

            const u16 firstGlyph = coverage.glyphs[setIndex];

            if(!GsubContextRuleSet_Parse(tableData + ruleSetOffset, tableSize - ruleSetOffset, firstGlyph, numGlyphs, lookupCount, &table.rules)) {
                std::printf("Font GSUB ContextSubst format 1 error: failed to parse sequence rule set %u.\n", setIndex);
                return false;
            }
        }

        *outTable = std::move(table);
        return true;
    }


    static bool GsubContextClassRule_Parse(const u8* tableData, u32 tableSize, u16 firstClass, u16 lookupCount, GsubContextClassRule* outRule) {
        if(tableData == nullptr || outRule == nullptr) {
            return false;
        }

        *outRule = {};

        constexpr u32 kHeaderSize = 4;

        if(tableSize < kHeaderSize) {
            std::printf("Font GSUB ContextSubst ClassSequenceRule error: table is too small.\n");
            return false;
        }

        const u16 glyphCount = ReadBigEndian16(tableData + 0);
        const u16 seqLookupCount = ReadBigEndian16(tableData + 2);

        if(glyphCount == 0) {
            std::printf("Font GSUB ContextSubst ClassSequenceRule error: glyph count cannot be zero.\n");
            return false;
        }

        const u32 storedClassCount = static_cast<u32>(glyphCount) - 1u;
        const u64 classBytes = static_cast<u64>(storedClassCount) * 2ull;
        const u64 lookupRecordBytes = static_cast<u64>(seqLookupCount) * 4ull;
        const u64 requiredSize = static_cast<u64>(kHeaderSize) + classBytes + lookupRecordBytes;

        if(requiredSize > tableSize) {
            std::printf("Font GSUB ContextSubst ClassSequenceRule error: rule data extends beyond table bounds.\n");
            return false;
        }

        GsubContextClassRule rule = {};

        rule.inputClasses.resize(glyphCount);
        rule.inputClasses[0] = firstClass;

        u32 offset = kHeaderSize;

        for(u32 classIndex = 0; classIndex < storedClassCount; ++classIndex) {
            rule.inputClasses[classIndex + 1] = ReadBigEndian16(tableData + offset);
            offset += 2;
        }

        rule.lookupRecords.resize(seqLookupCount);

        for(u32 recordIndex = 0; recordIndex < seqLookupCount; ++recordIndex) {
            SequenceLookupRecord record = {};

            record.sequenceIndex = ReadBigEndian16(tableData + offset + 0);
            record.lookupListIndex = ReadBigEndian16(tableData + offset + 2);

            if(record.sequenceIndex >= glyphCount) {
                std::printf(
                    "Font GSUB ContextSubst ClassSequenceRule error: sequence index %u exceeds input count %u.\n",
                    record.sequenceIndex,
                    glyphCount);
                return false;
            }

            if(record.lookupListIndex >= lookupCount) {
                std::printf(
                    "Font GSUB ContextSubst ClassSequenceRule error: lookup index %u exceeds LookupList count %u.\n",
                    record.lookupListIndex,
                    lookupCount);
                return false;
            }

            rule.lookupRecords[recordIndex] = record;
            offset += 4;
        }

        *outRule = std::move(rule);
        return true;
    }

    static bool GsubContextClassRuleSet_Parse(const u8* tableData, u32 tableSize, u16 firstClass, u16 lookupCount, Container::Array<GsubContextClassRule>* outRules) {
        if(tableData == nullptr || outRules == nullptr) {
            return false;
        }

        constexpr u32 kHeaderSize = 2;

        if(tableSize < kHeaderSize) {
            std::printf("Font GSUB ContextSubst ClassSequenceRuleSet error: table is too small.\n");
            return false;
        }

        const u16 classSeqRuleCount = ReadBigEndian16(tableData + 0);
        const u64 offsetArraySize = static_cast<u64>(classSeqRuleCount) * 2ull;
        const u64 requiredSize = static_cast<u64>(kHeaderSize) + offsetArraySize;

        if(requiredSize > tableSize) {
            std::printf("Font GSUB ContextSubst ClassSequenceRuleSet error: class sequence rule offset array extends beyond table bounds.\n");
            return false;
        }

        for(u32 ruleIndex = 0; ruleIndex < classSeqRuleCount; ++ruleIndex) {
            const u16 ruleOffset = ReadBigEndian16(tableData + kHeaderSize + ruleIndex * 2u);

            if(ruleOffset == 0 || ruleOffset >= tableSize) {
                std::printf(
                    "Font GSUB ContextSubst ClassSequenceRuleSet error: class sequence rule %u has invalid offset %u.\n",
                    ruleIndex,
                    ruleOffset);
                return false;
            }

            GsubContextClassRule rule = {};

            if(!GsubContextClassRule_Parse(tableData + ruleOffset, tableSize - ruleOffset, firstClass, lookupCount, &rule)) {
                std::printf("Font GSUB ContextSubst ClassSequenceRuleSet error: failed to parse class sequence rule %u.\n", ruleIndex);
                return false;
            }

            outRules->push_back(std::move(rule));
        }

        return true;
    }

    static bool GsubContextSubtable_ParseFormat2(const u8* tableData, u32 tableSize, u16 numGlyphs, u16 lookupCount, GsubContextClassSubtable* outTable) {
        if(tableData == nullptr || outTable == nullptr) {
            return false;
        }

        constexpr u32 kHeaderSize = 8;

        if(tableSize < kHeaderSize) {
            std::printf("Font GSUB ContextSubst format 2 error: table is too small.\n");
            return false;
        }

        const u16 coverageOffset = ReadBigEndian16(tableData + 2);
        const u16 classDefOffset = ReadBigEndian16(tableData + 4);
        const u16 classSeqRuleSetCount = ReadBigEndian16(tableData + 6);
        const u64 offsetArraySize = static_cast<u64>(classSeqRuleSetCount) * 2ull;
        const u64 requiredSize = static_cast<u64>(kHeaderSize) + offsetArraySize;

        if(requiredSize > tableSize) {
            std::printf("Font GSUB ContextSubst format 2 error: class sequence rule set offset array extends beyond table bounds.\n");
            return false;
        }

        if(coverageOffset == 0 || coverageOffset >= tableSize) {
            std::printf("Font GSUB ContextSubst format 2 error: invalid Coverage offset %u.\n", coverageOffset);
            return false;
        }

        if(classDefOffset == 0 || classDefOffset >= tableSize) {
            std::printf("Font GSUB ContextSubst format 2 error: invalid ClassDef offset %u.\n", classDefOffset);
            return false;
        }

        GsubContextClassSubtable table = {};

        if(!CoverageTable_Parse(tableData + coverageOffset, tableSize - coverageOffset, numGlyphs, &table.coverage)) {
            std::printf("Font GSUB ContextSubst format 2 error: failed to parse Coverage table.\n");
            return false;
        }

        if(!ClassDefTable_Parse(tableData + classDefOffset, tableSize - classDefOffset, numGlyphs, &table.classDef)) {
            std::printf("Font GSUB ContextSubst format 2 error: failed to parse ClassDef table.\n");
            return false;
        }

        for(u32 setIndex = 0; setIndex < classSeqRuleSetCount; ++setIndex) {
            const u16 ruleSetOffset = ReadBigEndian16(tableData + kHeaderSize + setIndex * 2u);

            //
            // NULL ClassSequenceRuleSet offsets are permitted.
            //
            if(ruleSetOffset == 0) {
                continue;
            }

            if(ruleSetOffset >= tableSize) {
                std::printf(
                    "Font GSUB ContextSubst format 2 error: class sequence rule set %u has invalid offset %u.\n",
                    setIndex,
                    ruleSetOffset);
                return false;
            }

            //
            // The index of this RuleSet is the class of the
            // first glyph in every rule contained by the set.
            //
            const u16 firstClass = static_cast<u16>(setIndex);

            if(!GsubContextClassRuleSet_Parse(tableData + ruleSetOffset, tableSize - ruleSetOffset, firstClass, lookupCount, &table.rules)) {
                std::printf("Font GSUB ContextSubst format 2 error: failed to parse class sequence rule set %u.\n", setIndex);
                return false;
            }
        }

        *outTable = std::move(table);
        return true;
    }


    static bool GsubContextSubtable_ParseFormat3(const u8* tableData, u32 tableSize, u16 numGlyphs, u16 lookupCount, GsubContextCoverageSubtable* outTable) {
        if(tableData == nullptr || outTable == nullptr) {
            return false;
        }

        *outTable = {};

        constexpr u32 kHeaderSize = 6;

        if(tableSize < kHeaderSize) {
            std::printf("Font GSUB ContextSubst format 3 error: table is too small.\n");
            return false;
        }

        const u16 glyphCount = ReadBigEndian16(tableData + 2);
        const u16 seqLookupCount = ReadBigEndian16(tableData + 4);

        if(glyphCount == 0) {
            std::printf("Font GSUB ContextSubst format 3 error: glyph count cannot be zero.\n");
            return false;
        }

        const u64 coverageOffsetBytes = static_cast<u64>(glyphCount) * 2ull;
        const u64 lookupRecordBytes = static_cast<u64>(seqLookupCount) * 4ull;
        const u64 requiredSize = static_cast<u64>(kHeaderSize) + coverageOffsetBytes + lookupRecordBytes;

        if(requiredSize > tableSize) {
            std::printf("Font GSUB ContextSubst format 3 error: Coverage offset array or lookup records extend beyond table bounds.\n");
            return false;
        }

        GsubContextCoverageSubtable table = {};

        table.inputCoverages.resize(glyphCount);
        table.lookupRecords.resize(seqLookupCount);

        // -----------------------------------------------------
        // Parse Coverage tables.
        // -----------------------------------------------------

        for(u32 coverageIndex = 0; coverageIndex < glyphCount; ++coverageIndex) {
            const u16 coverageOffset = ReadBigEndian16(tableData + kHeaderSize + coverageIndex * 2u);

            if(coverageOffset == 0 ||
                coverageOffset >= tableSize) {
                std::printf("Font GSUB ContextSubst format 3 error: Coverage %u has invalid offset %u.\n", coverageIndex, coverageOffset);
                return false;
            }

            if(!CoverageTable_Parse(tableData + coverageOffset, tableSize - coverageOffset, numGlyphs, &table.inputCoverages[coverageIndex])) {
                std::printf("Font GSUB ContextSubst format 3 error: failed to parse Coverage %u.\n", coverageIndex);
                return false;
            }
        }

        // -----------------------------------------------------
        // Parse SequenceLookupRecords.
        // -----------------------------------------------------

        const u32 lookupRecordsOffset = kHeaderSize + static_cast<u32>(coverageOffsetBytes);

        for(u32 recordIndex = 0; recordIndex < seqLookupCount; ++recordIndex) {
            const u32 offset = lookupRecordsOffset + recordIndex * 4u;

            SequenceLookupRecord record = {};

            record.sequenceIndex = ReadBigEndian16(tableData + offset);
            record.lookupListIndex = ReadBigEndian16(tableData + offset + 2);

            //
            // Preserve sequenceIndex as encoded.
            // Earlier substitutions can modify the sequence
            // before subsequent records are executed.
            //

            if(record.lookupListIndex >= lookupCount) {
                std::printf(
                    "Font GSUB ContextSubst format 3 error: lookup index %u exceeds LookupList count %u.\n",
                    record.lookupListIndex,
                    lookupCount);
                return false;
            }

            table.lookupRecords[recordIndex] = record;
        }

        *outTable = std::move(table);
        return true;
    }

    // Type 6

    static bool Gsub_ReadU16(const u8* tableData, u32 tableSize, u32* cursor, u16* outValue) {
        if(tableData == nullptr || cursor == nullptr || outValue == nullptr) {
            return false;
        }

        if(*cursor > tableSize || tableSize - *cursor < 2) {
            return false;
        }

        *outValue = ReadBigEndian16(tableData + *cursor);
        *cursor += 2;

        return true;
    }

    static bool Gsub_ReadGlyphSequence(const u8* tableData, u32 tableSize, u32* cursor, u16 count, u16 numGlyphs, Container::Array<u16>* outGlyphs) {
        if(tableData == nullptr || cursor == nullptr || outGlyphs == nullptr) {
            return false;
        }

        const u64 requiredBytes = static_cast<u64>(count) * sizeof(u16);

        if(*cursor > tableSize || requiredBytes > tableSize - *cursor) {
            return false;
        }

        for(u32 i = 0; i < count; ++i) {
            u16 glyph = 0;

            if(!Gsub_ReadU16(tableData, tableSize, cursor, &glyph)) {
                return false;
            }

            if(glyph >= numGlyphs) {
                std::printf("Font GSUB ChainContextSubst rule error: glyph %u exceeds font glyph count.\n", glyph);
                return false;
            }

            outGlyphs->push_back(glyph);
        }

        return true;
    }

    static bool GsubCoverageArray_Parse(const u8* tableData, u32 tableSize, u16 firstGlyph, u16 numGlyphs, u16 lookupCount, GsubChainContextRule* outRule) {
        if(tableData == nullptr || outRule == nullptr) {
            return false;
        }

        *outRule = {};

        u32 cursor = 0;
        GsubChainContextRule rule = {};

        // Backtrack sequence.
        u16 backtrackCount = 0;

        if(!Gsub_ReadU16(tableData, tableSize, &cursor, &backtrackCount) || !Gsub_ReadGlyphSequence(tableData, tableSize, &cursor, backtrackCount, numGlyphs, &rule.backtrackGlyphs)) {
            std::printf("Font GSUB ChainContextSubst rule error: invalid backtrack sequence.\n");
            return false;
        }

        // Input sequence.
        u16 inputCount = 0;

        if(!Gsub_ReadU16(tableData, tableSize, &cursor, &inputCount) || inputCount == 0) {
            std::printf("Font GSUB ChainContextSubst rule error: invalid input glyph count.\n");
            return false;
        }

        rule.inputGlyphs.push_back(firstGlyph);

        if(!Gsub_ReadGlyphSequence(tableData, tableSize, &cursor, static_cast<u16>(inputCount - 1), numGlyphs, &rule.inputGlyphs)) {
            std::printf("Font GSUB ChainContextSubst rule error: invalid input sequence.\n");
            return false;
        }

        // Lookahead sequence.
        u16 lookaheadCount = 0;

        if(!Gsub_ReadU16(tableData, tableSize, &cursor, &lookaheadCount) || !Gsub_ReadGlyphSequence(tableData, tableSize, &cursor, lookaheadCount, numGlyphs, &rule.lookaheadGlyphs)) {
            std::printf("Font GSUB ChainContextSubst rule error: invalid lookahead sequence.\n");
            return false;
        }

        // SequenceLookupRecords.
        u16 seqLookupCount = 0;

        if(!Gsub_ReadU16(tableData, tableSize, &cursor, &seqLookupCount)) {
            std::printf("Font GSUB ChainContextSubst rule error: missing lookup record count.\n");
            return false;
        }

        for(u32 i = 0; i < seqLookupCount; ++i) {
            SequenceLookupRecord record = {};

            if(!Gsub_ReadU16(tableData, tableSize, &cursor, &record.sequenceIndex) || !Gsub_ReadU16(tableData, tableSize, &cursor, &record.lookupListIndex)) {
                std::printf("Font GSUB ChainContextSubst rule error: truncated lookup records.\n");
                return false;
            }

            if(record.sequenceIndex >= inputCount) {
                std::printf("Font GSUB ChainContextSubst rule error: sequence index %u exceeds input count %u.\n", record.sequenceIndex, inputCount);
                return false;
            }

            if(record.lookupListIndex >= lookupCount) {
                std::printf("Font GSUB ChainContextSubst rule error: lookup index %u exceeds LookupList count %u.\n", record.lookupListIndex, lookupCount);
                return false;
            }

            rule.lookupRecords.push_back(record);
        }

        *outRule = std::move(rule);
        return true;
    }

    static bool GsubChainContextRuleSet_Parse(const u8* tableData, u32 tableSize, u16 firstGlyph, u16 numGlyphs, u16 lookupCount, Container::Array<GsubChainContextRule>* outRules) {
        if(tableData == nullptr || outRules == nullptr) {
            return false;
        }

        constexpr u32 kHeaderSize = 2;

        if(tableSize < kHeaderSize) {
            std::printf("Font GSUB ChainContextSubst RuleSet error: table is too small.\n");
            return false;
        }

        const u16 ruleCount = ReadBigEndian16(tableData);

        const u64 requiredSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(ruleCount) * sizeof(u16);

        if(requiredSize > tableSize) {
            std::printf("Font GSUB ChainContextSubst RuleSet error: rule offset array extends beyond table bounds.\n");
            return false;
        }

        Container::Array<GsubChainContextRule> rules = {};

        for(u32 ruleIndex = 0; ruleIndex < ruleCount; ++ruleIndex) {
            const u16 ruleOffset = ReadBigEndian16(tableData + kHeaderSize + ruleIndex * 2u);

            if(ruleOffset == 0 || ruleOffset >= tableSize) {
                std::printf(
                    "Font GSUB ChainContextSubst RuleSet error: rule %u has invalid offset %u.\n",
                    ruleIndex,
                    ruleOffset);
                return false;
            }

            GsubChainContextRule rule = {};

            if(!GsubCoverageArray_Parse(tableData + ruleOffset, tableSize - ruleOffset, firstGlyph, numGlyphs, lookupCount, &rule)) {
                std::printf("Font GSUB ChainContextSubst RuleSet error: failed to parse rule %u.\n", ruleIndex);
                return false;
            }

            rules.push_back(std::move(rule));
        }

        for(u32 i = 0; i < rules.size(); ++i) {
            outRules->push_back(std::move(rules[i]));
        }

        return true;
    }

    static bool GsubChainContextSubtable_ParseFormat1(const u8* tableData, u32 tableSize, u16 numGlyphs, u16 lookupCount, GsubChainContextSubtable* outTable) {
        if(tableData == nullptr || outTable == nullptr) {
            return false;
        }

        *outTable = {};

        constexpr u32 kHeaderSize = 6;

        if(tableSize < kHeaderSize) {
            std::printf("Font GSUB ChainContextSubst format 1 error: table is too small.\n");
            return false;
        }

        const u16 format = ReadBigEndian16(tableData + 0);
        const u16 coverageOffset = ReadBigEndian16(tableData + 2);
        const u16 ruleSetCount = ReadBigEndian16(tableData + 4);

        if(format != 1) {
            std::printf("Font GSUB ChainContextSubst format 1 error: invalid format %u.\n", format);
            return false;
        }

        const u64 requiredSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(ruleSetCount) * sizeof(u16);

        if(requiredSize > tableSize) {
            std::printf("Font GSUB ChainContextSubst format 1 error: RuleSet offset array extends beyond table bounds.\n");
            return false;
        }

        if(coverageOffset == 0 || coverageOffset >= tableSize) {
            std::printf("Font GSUB ChainContextSubst format 1 error: invalid Coverage offset %u.\n", coverageOffset);
            return false;
        }

        CoverageTable coverage = {};

        if(!CoverageTable_Parse(tableData + coverageOffset, tableSize - coverageOffset, numGlyphs, &coverage)) {
            std::printf("Font GSUB ChainContextSubst format 1 error: failed to parse Coverage table.\n");
            return false;
        }

        GsubChainContextSubtable table = {};

        if(coverage.glyphs.size() != ruleSetCount) {
            std::printf("Font GSUB ChainContextSubst format 1 error: Coverage and RuleSet counts differ.\n");
            return false;
        }

        for(u32 setIndex = 0; setIndex < ruleSetCount; ++setIndex) {
            const u16 ruleSetOffset = ReadBigEndian16(tableData + kHeaderSize + setIndex * 2u);

            // NULL RuleSet offsets are valid.
            if(ruleSetOffset == 0) {
                continue;
            }

            if(ruleSetOffset >= tableSize) {
                std::printf(
                    "Font GSUB ChainContextSubst format 1 error: RuleSet %u has invalid offset %u.\n",
                    setIndex,
                    ruleSetOffset);
                return false;
            }

            const u16 firstGlyph = coverage.glyphs[setIndex];

            if(!GsubChainContextRuleSet_Parse(tableData + ruleSetOffset, tableSize - ruleSetOffset, firstGlyph, numGlyphs, lookupCount, &table.rules)) {
                std::printf("Font GSUB ChainContextSubst format 1 error: failed to parse RuleSet %u.\n", setIndex);
                return false;
            }
        }

        *outTable = std::move(table);
        return true;
    }


    static bool GsubChainContextClassRule_Parse(const u8* tableData, u32 tableSize, u16 firstClass, u16 lookupCount, GsubChainContextClassRule* outRule) {
        if(tableData == nullptr || outRule == nullptr) {
            return false;
        }

        *outRule = {};

        u32 cursor = 0;
        GsubChainContextClassRule rule = {};

        // Backtrack classes, nearest preceding first.
        u16 backtrackCount = 0;

        if(!Gsub_ReadU16(tableData, tableSize, &cursor, &backtrackCount)) {
            std::printf("Font GSUB ChainContextClassRule error: missing backtrack count.\n");
            return false;
        }

        for(u32 i = 0; i < backtrackCount; ++i) {
            u16 classId = 0;

            if(!Gsub_ReadU16(
                tableData, tableSize, &cursor, &classId)) {
                std::printf("Font GSUB ChainContextClassRule error: truncated backtrack sequence.\n");
                return false;
            }

            rule.backtrackClasses.push_back(classId);
        }

        // Input classes. The first class comes from the parent set.
        u16 inputCount = 0;

        if(!Gsub_ReadU16(tableData, tableSize, &cursor, &inputCount) || inputCount == 0) {
            std::printf("Font GSUB ChainContextClassRule error: invalid input count.\n");
            return false;
        }

        rule.inputClasses.push_back(firstClass);

        for(u32 i = 1; i < inputCount; ++i) {
            u16 classId = 0;

            if(!Gsub_ReadU16(tableData, tableSize, &cursor, &classId)) {
                std::printf("Font GSUB ChainContextClassRule error: truncated input sequence.\n");
                return false;
            }

            rule.inputClasses.push_back(classId);
        }

        // Lookahead classes.
        u16 lookaheadCount = 0;

        if(!Gsub_ReadU16(tableData, tableSize, &cursor, &lookaheadCount)) {
            std::printf("Font GSUB ChainContextClassRule error: missing lookahead count.\n");
            return false;
        }

        for(u32 i = 0; i < lookaheadCount; ++i) {
            u16 classId = 0;

            if(!Gsub_ReadU16(tableData, tableSize, &cursor, &classId)) {
                std::printf("Font GSUB ChainContextClassRule error: truncated lookahead sequence.\n");
                return false;
            }

            rule.lookaheadClasses.push_back(classId);
        }

        // SequenceLookupRecords.
        u16 seqLookupCount = 0;

        if(!Gsub_ReadU16(tableData, tableSize, &cursor, &seqLookupCount)) {
            std::printf("Font GSUB ChainContextClassRule error: missing lookup record count.\n");
            return false;
        }

        for(u32 i = 0; i < seqLookupCount; ++i) {
            SequenceLookupRecord record = {};

            if(!Gsub_ReadU16(tableData, tableSize, &cursor, &record.sequenceIndex) || !Gsub_ReadU16(tableData, tableSize, &cursor, &record.lookupListIndex)) {
                std::printf("Font GSUB ChainContextClassRule error: truncated lookup records.\n");
                return false;
            }

            if(record.sequenceIndex >= inputCount) {
                std::printf("Font GSUB ChainContextClassRule error: sequence index %u exceeds input count %u.\n", record.sequenceIndex, inputCount);
                return false;
            }

            if(record.lookupListIndex >= lookupCount) {
                std::printf("Font GSUB ChainContextClassRule error: lookup index %u exceeds LookupList count %u.\n", record.lookupListIndex, lookupCount);
                return false;
            }

            rule.lookupRecords.push_back(record);
        }

        *outRule = std::move(rule);
        return true;
    }

    static bool GsubChainContextClassSet_Parse(const u8* tableData, u32 tableSize, u16 firstClass, u16 lookupCount, Container::Array<GsubChainContextClassRule>* outRules) {
        if(tableData == nullptr || outRules == nullptr) {
            return false;
        }

        constexpr u32 kHeaderSize = 2;

        if(tableSize < kHeaderSize) {
            std::printf("Font GSUB ChainContextClassSet error: table is too small.\n");
            return false;
        }

        const u16 ruleCount = ReadBigEndian16(tableData);

        const u64 requiredSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(ruleCount) * sizeof(u16);

        if(requiredSize > tableSize) {
            std::printf("Font GSUB ChainContextClassSet error: rule offset array extends beyond table bounds.\n");
            return false;
        }

        Container::Array<GsubChainContextClassRule> rules = {};

        for(u32 ruleIndex = 0; ruleIndex < ruleCount; ++ruleIndex) {
            const u16 ruleOffset = ReadBigEndian16(tableData + kHeaderSize + ruleIndex * 2u);

            if(ruleOffset == 0 || ruleOffset >= tableSize) {
                std::printf("Font GSUB ChainContextClassSet error: rule %u has invalid offset %u.\n", ruleIndex, ruleOffset);
                return false;
            }

            GsubChainContextClassRule rule = {};

            if(!GsubChainContextClassRule_Parse(tableData + ruleOffset, tableSize - ruleOffset, firstClass, lookupCount, &rule)) {
                std::printf("Font GSUB ChainContextClassSet error: failed to parse rule %u.\n", ruleIndex);
                return false;
            }

            rules.push_back(std::move(rule));
        }

        // Commit only after every rule has parsed successfully.
        for(u32 i = 0; i < rules.size(); ++i) {
            outRules->push_back(std::move(rules[i]));
        }

        return true;
    }

    static bool GsubChainContextSubtable_ParseFormat2(const u8* tableData, u32 tableSize, u16 numGlyphs, u16 lookupCount, GsubChainContextClassSubtable* outTable) {
        if(tableData == nullptr || outTable == nullptr) {
            return false;
        }

        constexpr u32 kHeaderSize = 12;

        if(tableSize < kHeaderSize) {
            std::printf("Font GSUB ChainContextSubst Format 2 error: table is too small.\n");
            return false;
        }

        const u16 format = ReadBigEndian16(tableData);
        const u16 coverageOffset = ReadBigEndian16(tableData + 2);
        const u16 backtrackClassDefOffset = ReadBigEndian16(tableData + 4);
        const u16 inputClassDefOffset = ReadBigEndian16(tableData + 6);
        const u16 lookaheadClassDefOffset = ReadBigEndian16(tableData + 8);
        const u16 classSetCount = ReadBigEndian16(tableData + 10);

        if(format != 2) {
            std::printf("Font GSUB ChainContextSubst Format 2 error: unexpected format %u.\n", format);
            return false;
        }

        const u64 requiredSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(classSetCount) * sizeof(u16);

        if(requiredSize > tableSize) {
            std::printf("Font GSUB ChainContextSubst Format 2 error: ClassSet offset array exceeds table bounds.\n");
            return false;
        }

        if(coverageOffset == 0 || coverageOffset >= tableSize || backtrackClassDefOffset == 0 || backtrackClassDefOffset >= tableSize ||
            inputClassDefOffset == 0 || inputClassDefOffset >= tableSize || lookaheadClassDefOffset == 0 || lookaheadClassDefOffset >= tableSize) {
            std::printf("Font GSUB ChainContextSubst Format 2 error: invalid Coverage or ClassDef offset.\n");
            return false;
        }

        GsubChainContextClassSubtable table = {};

        if(!CoverageTable_Parse(tableData + coverageOffset, tableSize - coverageOffset, numGlyphs, &table.coverage)) {
            std::printf("Font GSUB ChainContextSubst Format 2 error: failed to parse Coverage.\n");
            return false;
        }

        if(!ClassDefTable_Parse(tableData + backtrackClassDefOffset, tableSize - backtrackClassDefOffset, numGlyphs, &table.backtrackClassDef)) {
            std::printf("Font GSUB ChainContextSubst Format 2 error: failed to parse backtrack ClassDef.\n");
            return false;
        }

        if(!ClassDefTable_Parse(tableData + inputClassDefOffset, tableSize - inputClassDefOffset, numGlyphs, &table.inputClassDef)) {
            std::printf("Font GSUB ChainContextSubst Format 2 error: failed to parse input ClassDef.\n");
            return false;
        }

        if(!ClassDefTable_Parse(tableData + lookaheadClassDefOffset, tableSize - lookaheadClassDefOffset, numGlyphs, &table.lookaheadClassDef)) {
            std::printf("Font GSUB ChainContextSubst Format 2 error: failed to parse lookahead ClassDef.\n");
            return false;
        }

        for(u32 setIndex = 0; setIndex < classSetCount; ++setIndex) {
            const u16 setOffset = ReadBigEndian16(tableData + kHeaderSize + setIndex * 2u);

            // NULL ClassSet offsets are permitted.
            if(setOffset == 0) {
                continue;
            }

            if(setOffset >= tableSize) {
                std::printf("Font GSUB ChainContextSubst Format 2 error: ClassSet %u has invalid offset %u.\n", setIndex, setOffset);
                return false;
            }

            const u16 firstClass = static_cast<u16>(setIndex);

            if(!GsubChainContextClassSet_Parse(tableData + setOffset, tableSize - setOffset, firstClass, lookupCount, &table.rules)) {
                std::printf("Font GSUB ChainContextSubst Format 2 error: failed to parse ClassSet %u.\n", setIndex);
                return false;
            }
        }

        *outTable = std::move(table);
        return true;
    }


    static bool GsubCoverageArray_Parse(const u8* tableData, u32 tableSize, u16 numGlyphs, const Container::Array<u16>& offsets, Container::Array<CoverageTable>* outCoverages) {
        if(tableData == nullptr || outCoverages == nullptr) {
            return false;
        }

        Container::Array<CoverageTable> coverages = {};

        for(u32 i = 0; i < offsets.size(); ++i) {
            const u16 offset = offsets[i];

            if(offset == 0 || offset >= tableSize) {
                std::printf("Font GSUB ChainContextSubst Format 3 error: invalid Coverage offset %u.\n", offset);
                return false;
            }

            CoverageTable coverage = {};

            if(!CoverageTable_Parse(tableData + offset, tableSize - offset, numGlyphs, &coverage)) {
                std::printf("Font GSUB ChainContextSubst Format 3 error: failed to parse Coverage %u.\n", i);
                return false;
            }

            coverages.push_back(std::move(coverage));
        }

        *outCoverages = std::move(coverages);
        return true;
    }

    static bool GsubChainContextSubtable_ParseFormat3(const u8* tableData, u32 tableSize, u16 numGlyphs, u16 lookupCount, GsubChainContextCoverageSubtable* outTable) {
        if(tableData == nullptr || outTable == nullptr) {
            return false;
        }

        constexpr u32 kMinimumSize = 10;

        if(tableSize < kMinimumSize) {
            std::printf("Font GSUB ChainContextSubst Format 3 error: table is too small.\n");
            return false;
        }

        if(ReadBigEndian16(tableData) != 3) {
            std::printf("Font GSUB ChainContextSubst Format 3 error: incorrect format identifier.\n");
            return false;
        }

        u32 cursor = 2;

        GsubChainContextCoverageSubtable table = {};

        // --------------------------------------------
        // Backtrack Coverage offsets.
        // --------------------------------------------

        u16 backtrackCount = 0;

        if(!Gsub_ReadU16(tableData, tableSize, &cursor, &backtrackCount)) {
            return false;
        }

        Container::Array<u16> backtrackOffsets = {};

        for(u32 i = 0; i < backtrackCount; ++i) {
            u16 offset = 0;

            if(!Gsub_ReadU16(tableData, tableSize, &cursor, &offset)) {
                std::printf("Font GSUB ChainContextSubst Format 3 error: truncated backtrack offsets.\n");
                return false;
            }

            backtrackOffsets.push_back(offset);
        }

        // --------------------------------------------
        // Input Coverage offsets.
        // --------------------------------------------

        u16 inputCount = 0;

        if(!Gsub_ReadU16(tableData, tableSize, &cursor, &inputCount) || inputCount == 0) {
            std::printf("Font GSUB ChainContextSubst Format 3 error: invalid input count.\n");
            return false;
        }

        Container::Array<u16> inputOffsets = {};

        for(u32 i = 0; i < inputCount; ++i) {
            u16 offset = 0;

            if(!Gsub_ReadU16(tableData, tableSize, &cursor, &offset)) {
                std::printf("Font GSUB ChainContextSubst Format 3 error: truncated input offsets.\n");
                return false;
            }

            inputOffsets.push_back(offset);
        }

        // --------------------------------------------
        // Lookahead Coverage offsets.
        // --------------------------------------------

        u16 lookaheadCount = 0;

        if(!Gsub_ReadU16(tableData, tableSize, &cursor, &lookaheadCount)) {
            return false;
        }

        Container::Array<u16> lookaheadOffsets = {};

        for(u32 i = 0; i < lookaheadCount; ++i) {
            u16 offset = 0;

            if(!Gsub_ReadU16(tableData, tableSize, &cursor, &offset)) {
                std::printf("Font GSUB ChainContextSubst Format 3 error: truncated lookahead offsets.\n");
                return false;
            }

            lookaheadOffsets.push_back(offset);
        }

        // --------------------------------------------
        // SequenceLookupRecords.
        // --------------------------------------------

        u16 seqLookupCount = 0;

        if(!Gsub_ReadU16(tableData, tableSize, &cursor, &seqLookupCount)) {
            std::printf("Font GSUB ChainContextSubst Format 3 error: missing lookup record count.\n");
            return false;
        }

        for(u32 i = 0; i < seqLookupCount; ++i) {
            SequenceLookupRecord record = {};

            if(!Gsub_ReadU16(tableData, tableSize, &cursor, &record.sequenceIndex) ||
               !Gsub_ReadU16(tableData, tableSize, &cursor, &record.lookupListIndex)) {
                std::printf("Font GSUB ChainContextSubst Format 3 error: truncated lookup records.\n");
                return false;
            }

            if(record.sequenceIndex >= inputCount) {
                std::printf("Font GSUB ChainContextSubst Format 3 error: sequence index %u exceeds input count %u.\n", record.sequenceIndex, inputCount);
                return false;
            }

            if(record.lookupListIndex >= lookupCount) {
                std::printf("Font GSUB ChainContextSubst Format 3 error: invalid lookup index %u.\n", record.lookupListIndex);
                return false;
            }

            table.lookupRecords.push_back(record);
        }

        // --------------------------------------------
        // Parse Coverage tables.
        // --------------------------------------------

        if(!GsubCoverageArray_Parse(tableData, tableSize, numGlyphs, backtrackOffsets, &table.backtrackCoverages) ||
           !GsubCoverageArray_Parse(tableData, tableSize, numGlyphs, inputOffsets, &table.inputCoverages) ||
           !GsubCoverageArray_Parse(tableData, tableSize, numGlyphs, lookaheadOffsets, &table.lookaheadCoverages)) {
            return false;
        }

        *outTable = std::move(table);
        return true;
    }

    // Type 8

    static bool GsubReverseChainSingleSubtable_Parse(const u8* tableData, u32 tableSize, u16 numGlyphs, GsubReverseChainSingleSubtable* outTable) {

        if(tableData == nullptr || outTable == nullptr) {
            return false;
        }

        if(tableSize < 10) {
            std::printf("Font GSUB ReverseChainSingleSubst error: table is too small.\n");
            return false;
        }

        u32 cursor = 0;
        u16 format = 0;
        u16 coverageOffset = 0;
        u16 backtrackCount = 0;
        u16 lookaheadCount = 0;
        u16 glyphCount = 0;

        if(!Gsub_ReadU16(tableData, tableSize, &cursor, &format) ||
            !Gsub_ReadU16(tableData, tableSize, &cursor, &coverageOffset) ||
            !Gsub_ReadU16(tableData, tableSize, &cursor, &backtrackCount)) {
            return false;
        }

        if(format != 1) {
            std::printf("Font GSUB ReverseChainSingleSubst error: unsupported format %u.\n", format);
            return false;
        }

        GsubReverseChainSingleSubtable table = {};

        Container::Array<u16> backtrackOffsets = {};
        Container::Array<u16> lookaheadOffsets = {};

        // Backtrack Coverage offsets.
        for(u32 i = 0; i < backtrackCount; ++i) {
            u16 offset = 0;

            if(!Gsub_ReadU16(tableData, tableSize, &cursor, &offset)) {
                std::printf("Font GSUB ReverseChainSingleSubst error: truncated backtrack offsets.\n");
                return false;
            }

            backtrackOffsets.push_back(offset);
        }

        // Lookahead count.
        if(!Gsub_ReadU16(tableData, tableSize, &cursor, &lookaheadCount)) {
            std::printf("Font GSUB ReverseChainSingleSubst error: missing lookahead count.\n");
            return false;
        }

        // Lookahead Coverage offsets.
        for(u32 i = 0; i < lookaheadCount; ++i) {
            u16 offset = 0;

            if(!Gsub_ReadU16(tableData, tableSize, &cursor, &offset)) {
                std::printf("Font GSUB ReverseChainSingleSubst error: truncated lookahead offsets.\n");
                return false;
            }

            lookaheadOffsets.push_back(offset);
        }

        // Substitute glyph count.
        if(!Gsub_ReadU16(tableData, tableSize, &cursor, &glyphCount)) {
            std::printf("Font GSUB ReverseChainSingleSubst error: missing glyph count.\n");
            return false;
        }

        // Substitute glyph IDs.
        for(u32 i = 0; i < glyphCount; ++i) {
            u16 glyph = 0;

            if(!Gsub_ReadU16(tableData, tableSize, &cursor, &glyph)) {
                std::printf("Font GSUB ReverseChainSingleSubst error: truncated substitute glyphs.\n");
                return false;
            }

            if(glyph >= numGlyphs) {
                std::printf(
                    "Font GSUB ReverseChainSingleSubst error: substitute glyph %u exceeds font glyph count.\n",
                    glyph);
                return false;
            }

            table.substituteGlyphIDs.push_back(glyph);
        }

        // Primary Coverage.
        if(coverageOffset == 0 || coverageOffset >= tableSize) {
            std::printf("Font GSUB ReverseChainSingleSubst error: invalid primary Coverage offset.\n");
            return false;
        }

        if(!CoverageTable_Parse(tableData + coverageOffset, tableSize - coverageOffset, numGlyphs, &table.coverage)) {
            std::printf("Font GSUB ReverseChainSingleSubst error: failed to parse primary Coverage.\n");
            return false;
        }

        // Coverage count must match substitute glyph count.
        if(table.coverage.glyphs.size() != glyphCount) {
            std::printf("Font GSUB ReverseChainSingleSubst error: Coverage count does not match glyph count.\n");
            return false;
        }

        // Backtrack and lookahead Coverage tables.
        if(!GsubCoverageArray_Parse(tableData, tableSize, numGlyphs, backtrackOffsets, &table.backtrackCoverages) 
            || !GsubCoverageArray_Parse(tableData, tableSize, numGlyphs, lookaheadOffsets, &table.lookaheadCoverages)) {
            return false;
        }

        *outTable = std::move(table);
        return true;
    }

    // Table and Subtable

    static bool GsubSubtable_Parse(const u8* tableData, u32 tableSize, u16 lookupType, u16 numGlyphs, u16 lookupCount, GsubLookupData* outLookup) {

        if(tableData == nullptr || outLookup == nullptr) {
            return false;
        }

        switch(lookupType) {
            case 1:
            {
                GsubSingleSubtable table = {};
                if(!GsubSingleSubtable_Parse(tableData, tableSize, numGlyphs, &table)) {
                    std::printf("Font GSUB error: failed to parse Single Substitution subtable.\n");
                    return false;
                }

                const u32 index = static_cast<u32>(outLookup->singleSubtables.size());

                outLookup->singleSubtables.push_back(std::move(table));

                GsubSubtableRef ref = {};
                ref.lookupType = lookupType;
                ref.format = 0;
                ref.index = index;

                outLookup->subtableOrder.push_back(ref);
                return true;
            }
            case 2:
            {
                GsubMultipleSubtable table = {};
                if(!GsubMultipleSubtable_Parse(tableData, tableSize, numGlyphs, &table)) {
                    std::printf("Font GSUB error: failed to parse Multiple Substitution subtable.\n");
                    return false;
                }

                const u32 index = static_cast<u32>(outLookup->multipleSubtables.size());

                outLookup->multipleSubtables.push_back(std::move(table));

                GsubSubtableRef ref = {};
                ref.lookupType = lookupType;
                ref.format = 0;
                ref.index = index;

                outLookup->subtableOrder.push_back(ref);

                return true;
            }
            case 3:
            {
                GsubAlternateSubtable table = {};
                if(!GsubAlternateSubtable_Parse(tableData, tableSize, numGlyphs, &table)) {
                    std::printf("Font GSUB error: failed to parse Alternate Substitution subtable.\n");
                    return false;
                }

                const u32 index = static_cast<u32>(outLookup->alternateSubtables.size());

                outLookup->alternateSubtables.push_back(std::move(table));

                GsubSubtableRef ref = {};
                ref.lookupType = lookupType;
                ref.format = 0;
                ref.index = index;

                outLookup->subtableOrder.push_back(ref);

                return true;
            }
            case 4:
            {
                GsubLigatureSubtable table = {};
                if(!GsubLigatureSubtable_Parse(tableData, tableSize, numGlyphs, &table)) {
                    std::printf("Font GSUB error: failed to parse Ligature Substitution subtable.\n");
                    return false;
                }

                const u32 index = static_cast<u32>(outLookup->ligatureSubtables.size());

                outLookup->ligatureSubtables.push_back(std::move(table));

                GsubSubtableRef ref = {};
                ref.lookupType = lookupType;
                ref.format = 0;
                ref.index = index;

                outLookup->subtableOrder.push_back(ref);

                return true;
            }
            case 5:
            {
                if(tableSize < 2) {
                    std::printf("Font GSUB error: Contextual Substitution subtable is too small.\n");
                    return false;
                }

                const u16 format = ReadBigEndian16(tableData);

                GsubSubtableRef ref = {};
                ref.lookupType = 5;
                ref.format = format;

                switch(format) {
                    case 1:
                    {
                        GsubContextSubtable table = {};

                        if(!GsubContextSubtable_ParseFormat1(tableData, tableSize, numGlyphs, lookupCount, &table)) {
                            return false;
                        }

                        ref.index = static_cast<u32>(outLookup->contextSubtables.size());
                        outLookup->contextSubtables.push_back(std::move(table));
                        break;
                    }

                    case 2:
                    {
                        GsubContextClassSubtable table = {};

                        if(!GsubContextSubtable_ParseFormat2(tableData, tableSize, numGlyphs, lookupCount, &table)) {
                            return false;
                        }

                        ref.index = static_cast<u32>(outLookup->contextClassSubtables.size());
                        outLookup->contextClassSubtables.push_back(std::move(table));
                        break;
                    }

                    case 3:
                    {
                        GsubContextCoverageSubtable table = {};

                        if(!GsubContextSubtable_ParseFormat3(tableData, tableSize, numGlyphs, lookupCount, &table)) {
                            return false;
                        }

                        ref.index = static_cast<u32>(outLookup->contextCoverageSubtables.size());
                        outLookup->contextCoverageSubtables.push_back(std::move(table));
                        break;
                    }

                    default:
                        std::printf("Font GSUB error: unsupported Contextual Substitution format %u.\n", format);
                        return false;
                }

                outLookup->subtableOrder.push_back(ref);
                return true;
            }
            case 6:
            {
                if(tableSize < 2) {
                    std::printf("Font GSUB error: Chained Contextual Substitution subtable is too small.\n");
                    return false;
                }

                const u16 format = ReadBigEndian16(tableData);

                GsubSubtableRef ref = {};
                ref.lookupType = 6;
                ref.format = format;

                switch(format) {
                    case 1:
                    {
                        GsubChainContextSubtable table = {};

                        if(!GsubChainContextSubtable_ParseFormat1(tableData, tableSize, numGlyphs, lookupCount, &table)) {
                            return false;
                        }

                        ref.index = static_cast<u32>(outLookup->chainContextSubtables.size());

                        outLookup->chainContextSubtables.push_back(std::move(table));
                        break;
                    }

                    case 2:
                    {
                        GsubChainContextClassSubtable table = {};

                        if(!GsubChainContextSubtable_ParseFormat2(tableData, tableSize, numGlyphs, lookupCount, &table)) {
                            return false;
                        }

                        ref.index = static_cast<u32>(outLookup->chainContextClassSubtables.size());

                        outLookup->chainContextClassSubtables.push_back(std::move(table));
                        break;
                    }

                    case 3:
                    {
                        GsubChainContextCoverageSubtable table = {};

                        if(!GsubChainContextSubtable_ParseFormat3(tableData, tableSize, numGlyphs, lookupCount, &table)) {
                            return false;
                        }

                        ref.index = static_cast<u32>(outLookup->chainContextCoverageSubtables.size());

                        outLookup->chainContextCoverageSubtables.push_back(std::move(table));
                        break;
                    }

                    default:
                        std::printf(
                            "Font GSUB error: unsupported Chained Contextual Substitution format %u.\n",
                            format);
                        return false;
                }

                outLookup->subtableOrder.push_back(ref);
                return true;
            }
            case 8:
            {
                GsubReverseChainSingleSubtable table = {};

                if(!GsubReverseChainSingleSubtable_Parse(tableData, tableSize, numGlyphs, &table)) {
                    std::printf("Font GSUB ReverseChainSingleSubst error: failed to parse subtable.\n");
                    return false;
                }

                const u32 index = static_cast<u32>(outLookup->reverseChainSingleSubtables.size());

                outLookup->reverseChainSingleSubtables.push_back(std::move(table));

                GsubSubtableRef ref = {};
                ref.lookupType = lookupType;
                ref.format = 1;
                ref.index = index;

                outLookup->subtableOrder.push_back(ref);

                return true;
            }

            default:
                std::printf("Font GSUB error: invalid resolved lookup type %u.\n", lookupType);
                return false;
        }
    }

    static bool GsubTable_Verify(const GsubTable& table) {

        if(table.lookupData.size() != table.lookupList.lookups.size()) {
            std::printf("GSUB verification: lookup data count mismatch.\n");
            return false;
        }


        for(u32 i = 0; i < table.lookupList.lookups.size(); ++i) {
            const LookupTable& lookup = table.lookupList.lookups[i];
            const GsubLookupData& data = table.lookupData[i];

            switch(lookup.resolvedLookupType) {
                case 1:
                {
                    if(data.singleSubtables.size() != lookup.subTableOffsets.size() ||
                        data.subtableOrder.size() != lookup.subTableOffsets.size()) {
                        std::printf("GSUB Type 1 verification: subtable count mismatch.\n");
                        return false;
                    }

                    for(u32 j = 0; j < data.subtableOrder.size(); ++j) {
                        const GsubSubtableRef& ref = data.subtableOrder[j];

                        if(ref.lookupType != 1 || ref.index != j || ref.index >= data.singleSubtables.size()) {
                            std::printf("GSUB Type 1 verification: invalid reference.\n");
                            return false;
                        }
                    }

                    break;
                }

                case 2:
                {
                    if(data.multipleSubtables.size() != lookup.subTableOffsets.size() ||
                        data.subtableOrder.size() != lookup.subTableOffsets.size()) {
                        std::printf("GSUB Type 2 verification: subtable count mismatch.\n");
                        return false;
                    }

                    for(u32 j = 0; j < data.subtableOrder.size(); ++j) {
                        const GsubSubtableRef& ref = data.subtableOrder[j];

                        if(ref.lookupType != 2 || ref.index != j || ref.index >= data.multipleSubtables.size()) {
                            std::printf("GSUB Type 2 verification: invalid reference.\n");
                            return false;
                        }
                    }

                    break;
                }
                case 3:
                {
                    if(data.alternateSubtables.size() != lookup.subTableOffsets.size() ||
                        data.subtableOrder.size() != lookup.subTableOffsets.size()) {
                        std::printf("GSUB Type 3 verification: subtable count mismatch.\n");
                        return false;
                    }

                    for(u32 j = 0; j < data.subtableOrder.size(); ++j) {
                        const GsubSubtableRef& ref = data.subtableOrder[j];

                        if(ref.lookupType != 3 || ref.index != j || ref.index >= data.alternateSubtables.size()) {
                            std::printf("GSUB Type 3 verification: invalid reference.\n");
                            return false;
                        }
                    }

                    break;
                }
                case 4:
                {
                    if(data.ligatureSubtables.size() != lookup.subTableOffsets.size() ||
                        data.subtableOrder.size() != lookup.subTableOffsets.size()) {
                        std::printf("GSUB Type 4 verification: subtable count mismatch.\n");
                        return false;
                    }

                    for(u32 j = 0; j < data.subtableOrder.size(); ++j) {
                        const GsubSubtableRef& ref = data.subtableOrder[j];

                        if(ref.lookupType != 4 || ref.index != j || ref.index >= data.ligatureSubtables.size()) {
                            std::printf("GSUB Type 4 verification: invalid reference.\n");
                            return false;
                        }
                    }

                    break;
                }
                case 5:
                {
                    if(data.subtableOrder.size() != lookup.subTableOffsets.size()) {
                        std::printf("GSUB Type 5 verification: subtable count mismatch.\n");
                        return false;
                    }

                    u32 format1Count = 0;
                    u32 format2Count = 0;
                    u32 format3Count = 0;

                    for(u32 j = 0; j < data.subtableOrder.size(); ++j) {
                        const GsubSubtableRef& ref = data.subtableOrder[j];

                        if(ref.lookupType != 5) {
                            std::printf("GSUB Type 5 verification: invalid lookup type.\n");
                            return false;
                        }

                        switch(ref.format) {
                            case 1:
                            {
                                if(ref.index != format1Count || ref.index >= data.contextSubtables.size()) {
                                    std::printf("GSUB Type 5 verification: invalid Format 1 reference.\n");
                                    return false;
                                }
                                ++format1Count;

                                break;
                            }

                            case 2:
                            {
                                if(ref.index != format2Count || ref.index >= data.contextClassSubtables.size()) {
                                    std::printf("GSUB Type 5 verification: invalid Format 2 reference.\n");
                                    return false;
                                }
                                ++format2Count;

                                break;
                            }

                            case 3:
                            {
                                if(ref.index != format3Count || ref.index >= data.contextCoverageSubtables.size()) {
                                    std::printf("GSUB Type 5 verification: invalid Format 3 reference.\n");
                                    return false;
                                }
                                ++format3Count;

                                break;
                            }

                            default:
                                std::printf(
                                    "GSUB Type 5 verification: invalid format %u.\n",
                                    ref.format);
                                return false;
                        }
                    }

                    // Ensure no stored subtables were left unreferenced.
                    if(format1Count != data.contextSubtables.size() ||
                        format2Count != data.contextClassSubtables.size() ||
                        format3Count != data.contextCoverageSubtables.size()) {

                        std::printf("GSUB Type 5 verification: unreferenced subtables detected.\n");
                        return false;
                    }

                    break;
                }
                case 6:
                {
                    if(data.subtableOrder.size() != lookup.subTableOffsets.size()) {
                        std::printf("GSUB Type 6 verification: subtable count mismatch.\n");
                        return false;
                    }

                    u32 format1Count = 0;
                    u32 format2Count = 0;
                    u32 format3Count = 0;

                    for(u32 j = 0; j < data.subtableOrder.size(); ++j) {
                        const GsubSubtableRef& ref = data.subtableOrder[j];

                        if(ref.lookupType != 6) {
                            std::printf("GSUB Type 6 verification: invalid lookup type.\n");
                            return false;
                        }

                        switch(ref.format) {
                            case 1:
                            {
                                if(ref.index != format1Count || ref.index >= data.chainContextSubtables.size()) {
                                    std::printf("GSUB Type 6 verification: invalid Format 1 reference.\n");
                                    return false;
                                }
                                ++format1Count;

                                break;
                            }

                            case 2:
                            {
                                if(ref.index != format2Count || ref.index >= data.chainContextClassSubtables.size()) {

                                    std::printf("GSUB Type 6 verification: invalid Format 2 reference.\n");
                                    return false;
                                }
                                ++format2Count;

                                break;
                            }

                            case 3:
                            {
                                if(ref.index != format3Count || ref.index >= data.chainContextCoverageSubtables.size()) {

                                    std::printf("GSUB Type 6 verification: invalid Format 3 reference.\n");
                                    return false;
                                }
                                ++format3Count;

                                break;
                            }

                            default:
                                std::printf("GSUB Type 6 verification: invalid format %u.\n", ref.format);
                                return false;
                        }
                    }

                    // Ensure every stored subtable has exactly one reference.
                    if(format1Count != data.chainContextSubtables.size() ||
                        format2Count != data.chainContextClassSubtables.size() ||
                        format3Count != data.chainContextCoverageSubtables.size()) {

                        std::printf("GSUB Type 6 verification: unreferenced subtables detected.\n");
                        return false;
                    }

                    break;
                }
                case 8:
                {
                    if(data.reverseChainSingleSubtables.size() != lookup.subTableOffsets.size() ||
                        data.subtableOrder.size() != lookup.subTableOffsets.size()) {
                        std::printf("GSUB Type 8 verification: subtable count mismatch.\n");
                        return false;
                    }

                    for(u32 j = 0; j < data.subtableOrder.size(); ++j) {
                        const GsubSubtableRef& ref = data.subtableOrder[j];

                        if(ref.lookupType != 8 || ref.format != 1 || ref.index != j ||
                            ref.index >= data.reverseChainSingleSubtables.size()) {
                            std::printf("GSUB Type 8 verification: invalid reference.\n");
                            return false;
                        }

                        const GsubReverseChainSingleSubtable& subtable = data.reverseChainSingleSubtables[ref.index];

                        // Each covered input glyph maps to one substitute glyph.
                        if(subtable.coverage.glyphs.size() != subtable.substituteGlyphIDs.size()) {
                            std::printf("GSUB Type 8 verification: coverage and substitution count mismatch.\n");
                            return false;
                        }
                    }

                    break;
                }

                default:
                    std::printf("GSUB verification: unsupported resolved lookup type %u.\n", lookup.resolvedLookupType);
                    return false;
            }
        }

        return true;
    }

    bool GsubTable_Parse(const FontFile& file, const TableRecord& record, u16 numGlyphs, GsubTable* outTable) {
        if(outTable == nullptr) {
            std::printf("Font GSUB error: output table is null.\n");
            return false;
        }

        *outTable = {};

        if(file.data == nullptr) {
            std::printf("Font GSUB error: font file has no data.\n");
            return false;
        }

        const u64 tableOffset = record.offset;
        const u64 tableLength = record.length;

        if(tableOffset > file.size || tableLength > file.size - tableOffset) {
            std::printf("Font GSUB error: table lies outside file bounds.\n");
            return false;
        }

        if(tableLength < 10) {
            std::printf("Font GSUB error: table is too small.\n");
            return false;
        }

        const u8* data = file.data + tableOffset;
        GsubTable table = {};

        table.majorVersion = ReadBigEndian16(data + 0);
        table.minorVersion = ReadBigEndian16(data + 2);

        u32 minimumSize = 0;

        if(table.majorVersion == 1 && table.minorVersion == 0) {
            minimumSize = 10;
        }
        else if(table.majorVersion == 1 && table.minorVersion == 1) {
            minimumSize = 14;
        }
        else {
            std::printf(
                "Font GSUB error: unsupported version %u.%u.\n",
                table.majorVersion,
                table.minorVersion);

            return false;
        }

        if(tableLength < minimumSize) {
            std::printf(
                "Font GSUB error: version %u.%u requires at least %u bytes, but table has %llu.\n",
                table.majorVersion,
                table.minorVersion,
                minimumSize,
                static_cast<unsigned long long>(tableLength));

            return false;
        }

        const u16 scriptListOffset = ReadBigEndian16(data + 4);
        const u16 featureListOffset = ReadBigEndian16(data + 6);
        const u16 lookupListOffset = ReadBigEndian16(data + 8);
        u32 featureVariationsOffset = 0;

        if(table.majorVersion == 1 && table.minorVersion >= 1) {
            featureVariationsOffset = ReadBigEndian32(data + 10);
        }

        auto ValidateOffset = [&](u32 offset, const char* name) -> bool {
            if(offset == 0) {
                std::printf("Font GSUB error: %s offset is null.\n", name);
                return false;
            }

            if(offset >= tableLength) {
                std::printf("Font GSUB error: %s offset lies outside the GSUB table.\n", name);
                return false;
            }

            return true;
        };

        if(!ValidateOffset(scriptListOffset, "ScriptList")) {
            return false;
        }

        if(!ValidateOffset(featureListOffset, "FeatureList")) {
            return false;
        }

        if(!ValidateOffset(lookupListOffset, "LookupList")) {
            return false;
        }

        if(!ScriptList_Parse(data + scriptListOffset, static_cast<u32>(tableLength - scriptListOffset), &table.scriptList)) {
            std::printf("Font GSUB error: failed to parse ScriptList.\n");
            return false;
        }

        if(!FeatureList_Parse(data + featureListOffset, static_cast<u32>(tableLength - featureListOffset), &table.featureList)) {
            std::printf("Font GSUB error: failed to parse FeatureList.\n");
            return false;
        }

        if(featureVariationsOffset != 0 && featureVariationsOffset >= tableLength) {
            std::printf("Font GSUB error: FeatureVariations offset lies outside the GSUB table.\n");
            return false;
        }

        if(!LookupList_Parse(data + lookupListOffset, static_cast<u32>(tableLength - lookupListOffset), &table.lookupList)) {
            std::printf("Font GSUB error: failed to parse LookupList.\n");
            return false;
        }

        const u8* lookupListData = data + lookupListOffset;
        const u32 lookupListSize = static_cast<u32>(tableLength - lookupListOffset);
        table.lookupData.resize(table.lookupList.lookups.size());

        for(u32 lookupIndex = 0; lookupIndex < table.lookupList.lookups.size(); ++lookupIndex) {
            LookupTable& lookup = table.lookupList.lookups[lookupIndex];
            const u32 lookupOffset = lookup.sourceOffset;

            if(lookupOffset >= lookupListSize) {
                std::printf("Font GSUB error: lookup %u source offset lies outside LookupList bounds.\n", lookupIndex);
                return false;
            }

            const u8* lookupData = lookupListData + lookupOffset;
            const u32 lookupSize = lookupListSize - lookupOffset;
            u16 resolvedType = lookup.lookupType;

            bool hasResolvedType = lookup.lookupType != 7;

            for(u32 subtableIndex = 0; subtableIndex < lookup.subTableOffsets.size(); ++subtableIndex) {
                const u16 subtableOffset = lookup.subTableOffsets[subtableIndex];

                if(subtableOffset >= lookupSize) {
                    std::printf("Font GSUB error: lookup %u subtable %u lies outside lookup bounds.\n", lookupIndex, subtableIndex);
                    return false;
                }

                const u8* subtableData = lookupData + subtableOffset;
                u32 subtableSize = lookupSize - subtableOffset;
                u16 actualLookupType = lookup.lookupType;

                //
                // Lookup Type 7 is only a wrapper around
                // another GSUB lookup type.
                //
                if(lookup.lookupType == 7) {
                    u16 extensionLookupType = 0;
                    u32 extensionOffset = 0;

                    if(!GsubExtensionSubtable_Parse(subtableData, subtableSize, &extensionLookupType, &extensionOffset)) {
                        std::printf("Font GSUB error: failed to parse extension subtable %u in lookup %u.\n", subtableIndex, lookupIndex);

                        return false;
                    }

                    //
                    // Every ExtensionSubst belonging to the
                    // same Lookup must wrap the same lookup type.
                    //
                    if(!hasResolvedType) {
                        resolvedType = extensionLookupType;
                        hasResolvedType = true;
                    }
                    else if(extensionLookupType != resolvedType) {
                        std::printf(
                            "Font GSUB error: extension lookup %u contains mixed lookup types %u and %u.\n",
                            lookupIndex,
                            resolvedType,
                            extensionLookupType);

                        return false;
                    }

                    actualLookupType = extensionLookupType;
                    subtableData += extensionOffset;
                    subtableSize -= extensionOffset;
                }

                if(!GsubSubtable_Parse(subtableData, subtableSize, actualLookupType, numGlyphs, static_cast<u16>(table.lookupList.lookups.size()), &table.lookupData[lookupIndex])) {
                    std::printf(
                        "Font GSUB error: failed to parse subtable %u in lookup %u (type %u).\n",
                        subtableIndex,
                        lookupIndex,
                        actualLookupType);

                    return false;
                }
            }

            if(lookup.lookupType == 7) {
                if(!hasResolvedType) {
                    std::printf("Font GSUB error: extension lookup %u contains no subtables.\n", lookupIndex);
                    return false;
                }

                lookup.resolvedLookupType = resolvedType;
            }
        }

        if(!GsubTable_Verify(table)) {
            std::printf("Font GSUB error: semantic verification failed.\n");
            return false;
        }

        *outTable = std::move(table);
        return true;
    }

}