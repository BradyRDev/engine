#include "gdef_table.h"

#include <font_endian.h>
#include <utility>

namespace Font {

    static bool GdefTable_ValidateOffset(u32 offset, u64 tableLength, const char* name) {
        if(offset == 0) {
            return true;
        }

        if(offset >= tableLength) {
            std::printf("Font GDEF error: %s offset lies outside the GDEF table.\n", name);
            return false;
        }

        return true;
    }

    static bool AttachPoint_Parse(const u8* tableData, u32 tableSize, AttachPoint* outPoint) {
        if(tableData == nullptr || outPoint == nullptr) {
            return false;
        }

        *outPoint = {};

        if(tableSize < 2) {
            std::printf("Font GDEF AttachPoint error: table is too small.\n");
            return false;
        }

        const u16 pointCount = ReadBigEndian16(tableData + 0);
        const u64 requiredSize = 2ull + static_cast<u64>(pointCount) * 2ull;

        if(requiredSize > tableSize) {
            std::printf("Font GDEF AttachPoint error: point array extends beyond table bounds.\n");
            return false;
        }

        outPoint->pointIndices.resize(pointCount);

        u16 previousPoint = 0;
        bool hasPreviousPoint = false;

        for(u32 index = 0; index < pointCount; ++index) {
            const u16 pointIndex = ReadBigEndian16(tableData + 2u + index * 2u);

            if(hasPreviousPoint && pointIndex <= previousPoint) {
                std::printf("Font GDEF AttachPoint error: point indices are not strictly increasing.\n");
                return false;
            }

            outPoint->pointIndices[index] = pointIndex;
            previousPoint = pointIndex;
            hasPreviousPoint = true;
        }

        return true;
    }

    static bool AttachList_Parse(const u8* tableData, u32 tableSize, u16 numGlyphs, AttachList* outList) {
        if(tableData == nullptr || outList == nullptr) {
            return false;
        }

        *outList = {};

        static constexpr u32 kHeaderSize = 4;

        if(tableSize < kHeaderSize) {
            std::printf("Font GDEF AttachList error: table is too small.\n");
            return false;
        }

        const u16 coverageOffset = ReadBigEndian16(tableData + 0);
        const u16 glyphCount = ReadBigEndian16(tableData + 2);
        const u64 requiredHeaderSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(glyphCount) * 2ull;

        if(requiredHeaderSize > tableSize) {
            std::printf("Font GDEF AttachList error: AttachPoint offset array extends beyond table bounds.\n");
            return false;
        }

        if(coverageOffset == 0 || coverageOffset >= tableSize) {
            std::printf("Font GDEF AttachList error: invalid Coverage offset.\n");
            return false;
        }

        AttachList list = {};

        if(!CoverageTable_Parse(tableData + coverageOffset, tableSize - coverageOffset, numGlyphs, &list.coverage)) {
            std::printf("Font GDEF AttachList error: failed to parse Coverage table.\n");
            return false;
        }

        if(list.coverage.glyphs.size() != glyphCount) {
            std::printf(
                "Font GDEF AttachList error: Coverage contains %llu glyphs, but AttachList declares %u.\n",
                static_cast<unsigned long long>(list.coverage.glyphs.size()),
                glyphCount);

            return false;
        }

        list.attachPoints.resize(glyphCount);

        for(u32 glyphIndex = 0; glyphIndex < glyphCount; ++glyphIndex) {
            const u16 attachPointOffset = ReadBigEndian16(tableData + kHeaderSize + glyphIndex * 2u);

            if(attachPointOffset == 0 || attachPointOffset >= tableSize) {
                std::printf(
                    "Font GDEF AttachList error: AttachPoint %u has invalid offset %u.\n",
                    glyphIndex,
                    attachPointOffset);

                return false;
            }

            if(!AttachPoint_Parse(tableData + attachPointOffset, tableSize - attachPointOffset, &list.attachPoints[glyphIndex])) {
                std::printf("Font GDEF AttachList error: failed to parse AttachPoint %u.\n", glyphIndex);
                return false;
            }
        }

        *outList = std::move(list);
        return true;
    }

    static bool CaretValue_Parse(const u8* tableData, u32 tableSize, CaretValue* outValue) {
        if(tableData == nullptr || outValue == nullptr) {
            return false;
        }

        *outValue = {};

        if(tableSize < 2) {
            std::printf("Font GDEF CaretValue error: table is too small.\n");
            return false;
        }

        const u16 format = ReadBigEndian16(tableData + 0);
        CaretValue value = {};
        value.format = format;

        switch(format) {
            case 1: 
            {
                if(tableSize < 4) {
                    std::printf("Font GDEF CaretValue format 1 error: table is too small.\n");
                    return false;
                }
                value.coordinate = ReadSignedBigEndian16(tableData + 2);
                break;
            }

            case 2:
            {
                if(tableSize < 4) {
                    std::printf("Font GDEF CaretValue format 2 error: table is too small.\n");
                    return false;
                }
                value.pointIndex = ReadBigEndian16(tableData + 2);
                break;
            }

            case 3:
            {
                if(tableSize < 6) {
                    std::printf("Font GDEF CaretValue format 3 error: table is too small.\n");
                    return false;
                }

                value.coordinate = ReadSignedBigEndian16(tableData + 2);
                const u16 deviceOffset = ReadBigEndian16(tableData + 4);

                if(deviceOffset != 0) {
                    if(deviceOffset >= tableSize) {
                        std::printf("Font GDEF CaretValue format 3 error: Device/VariationIndex offset lies outside table bounds.\n");
                        return false;
                    }

                    if(!DeviceTable_Parse(tableData + deviceOffset, tableSize - deviceOffset, &value.deviceTable)) {
                        std::printf("Font GDEF CaretValue format 3 error: failed to parse Device/VariationIndex table.\n");
                        return false;
                    }
                    value.hasDeviceTable = true;
                }

                break;
            }

            default:
            {
                std::printf("Font GDEF CaretValue error: unsupported format %u.\n", format);
                return false;
            }
        }

        *outValue = std::move(value);
        return true;
    }

    static bool LigGlyph_Parse(const u8* tableData, u32 tableSize, LigGlyph* outGlyph) {
        if(tableData == nullptr || outGlyph == nullptr) {
            return false;
        }

        *outGlyph = {};

        if(tableSize < 2) {
            std::printf("Font GDEF LigGlyph error: table is too small.\n");
            return false;
        }

        const u16 caretCount = ReadBigEndian16(tableData + 0);
        const u64 requiredHeaderSize = 2ull + static_cast<u64>(caretCount) * 2ull;

        if(requiredHeaderSize > tableSize) {
            std::printf("Font GDEF LigGlyph error: CaretValue offset array extends beyond table bounds.\n");
            return false;
        }

        LigGlyph glyph = {};
        glyph.carets.resize(caretCount);

        for(u32 caretIndex = 0; caretIndex < caretCount; ++caretIndex) {
            const u16 caretOffset = ReadBigEndian16(tableData + 2u + caretIndex * 2u);

            if(caretOffset == 0 || caretOffset >= tableSize) {
                std::printf("Font GDEF LigGlyph error: CaretValue %u has invalid offset %u.\n", caretIndex, caretOffset);
                return false;
            }

            if(!CaretValue_Parse(tableData + caretOffset, tableSize - caretOffset, &glyph.carets[caretIndex])) {
                std::printf("Font GDEF LigGlyph error: failed to parse CaretValue %u.\n", caretIndex);
                return false;
            }
        }

        *outGlyph = std::move(glyph);
        return true;
    }

    static bool LigCaretList_Parse(const u8* tableData, u32 tableSize, u16 numGlyphs, LigCaretList* outList) {
        if(tableData == nullptr || outList == nullptr) {
            return false;
        }

        *outList = {};

        static constexpr u32 kHeaderSize = 4;

        if(tableSize < kHeaderSize) {
            std::printf("Font GDEF LigCaretList error: table is too small.\n");
            return false;
        }

        const u16 coverageOffset = ReadBigEndian16(tableData + 0);
        const u16 ligGlyphCount = ReadBigEndian16(tableData + 2);
        const u64 requiredHeaderSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(ligGlyphCount) * 2ull;

        if(requiredHeaderSize > tableSize) {
            std::printf("Font GDEF LigCaretList error: LigGlyph offset array extends beyond table bounds.\n");
            return false;
        }

        if(coverageOffset == 0 || coverageOffset >= tableSize) {
            std::printf("Font GDEF LigCaretList error: invalid Coverage offset.\n");
            return false;
        }

        LigCaretList list = {};

        if(!CoverageTable_Parse(tableData + coverageOffset, tableSize - coverageOffset, numGlyphs, &list.coverage)) {
            std::printf("Font GDEF LigCaretList error: failed to parse Coverage table.\n");
            return false;
        }

        if(list.coverage.glyphs.size() != ligGlyphCount) {
            std::printf(
                "Font GDEF LigCaretList error: Coverage contains %llu glyphs, but LigCaretList declares %u.\n",
                static_cast<unsigned long long>(list.coverage.glyphs.size()),
                ligGlyphCount);

            return false;
        }

        list.ligGlyphs.resize(ligGlyphCount);

        for(u32 glyphIndex = 0; glyphIndex < ligGlyphCount; ++glyphIndex) {
            const u16 ligGlyphOffset = ReadBigEndian16(tableData + kHeaderSize + glyphIndex * 2u);

            if(ligGlyphOffset == 0 || ligGlyphOffset >= tableSize) {
                std::printf(
                    "Font GDEF LigCaretList error: LigGlyph %u has invalid offset %u.\n",
                    glyphIndex,
                    ligGlyphOffset);

                return false;
            }

            if(!LigGlyph_Parse(tableData + ligGlyphOffset, tableSize - ligGlyphOffset, &list.ligGlyphs[glyphIndex])) {
                std::printf("Font GDEF LigCaretList error: failed to parse LigGlyph %u.\n", glyphIndex);
                return false;
            }
        }

        *outList = std::move(list);
        return true;
    }

    static bool MarkGlyphSetsDef_Parse(const u8* tableData, u32 tableSize, u16 numGlyphs, MarkGlyphSetsDef* outSets) {
        if(tableData == nullptr || outSets == nullptr) {
            return false;
        }

        *outSets = {};

        static constexpr u32 kHeaderSize = 4;
        static constexpr u16 kSupportedFormat = 1;

        if(tableSize < kHeaderSize) {
            std::printf("Font GDEF MarkGlyphSetsDef error: table is too small.\n");
            return false;
        }

        const u16 format = ReadBigEndian16(tableData + 0);
        const u16 markSetCount = ReadBigEndian16(tableData + 2);

        if(format != kSupportedFormat) {
            std::printf("Font GDEF MarkGlyphSetsDef error: unsupported format %u.\n", format);
            return false;
        }

        const u64 requiredHeaderSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(markSetCount) * 4ull;

        if(requiredHeaderSize > tableSize) {
            std::printf("Font GDEF MarkGlyphSetsDef error: Coverage offset array extends beyond table bounds.\n");
            return false;
        }

        MarkGlyphSetsDef sets = {};

        sets.sets.resize(markSetCount);

        for(u32 setIndex = 0; setIndex < markSetCount; ++setIndex) {
            const u32 coverageOffset = ReadBigEndian32(tableData + kHeaderSize + setIndex * 4u);

            if(coverageOffset == 0 || coverageOffset >= tableSize) {
                std::printf(
                    "Font GDEF MarkGlyphSetsDef error: set %u has invalid Coverage offset %u.\n",
                    setIndex,
                    coverageOffset);

                return false;
            }

            if(!CoverageTable_Parse(tableData + coverageOffset, tableSize - coverageOffset, numGlyphs, &sets.sets[setIndex])) {
                std::printf("Font GDEF MarkGlyphSetsDef error: failed to parse Coverage table for set %u.\n", setIndex);
                return false;
            }
        }

        *outSets = std::move(sets);
        return true;
    }

    bool GdefTable_Parse(const FontFile& file, const TableRecord& record, u16 numGlyphs, GdefTable* outTable) {
        if(outTable == nullptr) {
            std::printf("Font GDEF error: output table is null.\n");
            return false;
        }

        *outTable = {};

        if(file.data == nullptr) {
            std::printf("Font GDEF error: font file has no data.\n");
            return false;
        }

        const u64 tableOffset = record.offset;
        const u64 tableLength = record.length;

        if(tableOffset > file.size || tableLength > file.size - tableOffset) {
            std::printf("Font GDEF error: table lies outside file bounds.\n");
            return false;
        }

        if(tableLength < 4) {
            std::printf("Font GDEF error: table is too small to contain a version.\n");
            return false;
        }

        const u8* data = file.data + tableOffset;
        GdefTable table = {};

        table.majorVersion = ReadBigEndian16(data + 0);
        table.minorVersion = ReadBigEndian16(data + 2);

        u32 minimumSize = 0;

        if(table.majorVersion == 1 && table.minorVersion == 0) {
            minimumSize = 12;
        }
        else if(table.majorVersion == 1 && table.minorVersion == 2) {
            minimumSize = 14;
        }
        else if(table.majorVersion == 1 && table.minorVersion == 3) {
            minimumSize = 18;
        }
        else {
            std::printf("Font GDEF error: unsupported version %u.%u.\n", table.majorVersion, table.minorVersion);
            return false;
        }

        if(tableLength < minimumSize) {
            std::printf(
                "Font GDEF error: version %u.%u requires at least %u bytes, but table has %llu.\n",
                table.majorVersion,
                table.minorVersion,
                minimumSize,
                static_cast<unsigned long long>(tableLength));

            return false;
        }

        const u16 glyphClassDefOffset = ReadBigEndian16(data + 4);
        const u16 attachListOffset = ReadBigEndian16(data + 6);
        const u16 ligCaretListOffset = ReadBigEndian16(data + 8);
        const u16 markAttachClassDefOffset = ReadBigEndian16(data + 10);

        u16 markGlyphSetsDefOffset = 0;
        u32 itemVarStoreOffset = 0;

        if(table.majorVersion == 1 && table.minorVersion >= 2) {
            markGlyphSetsDefOffset = ReadBigEndian16(data + 12);
        }

        if(table.majorVersion == 1 && table.minorVersion >= 3) {
            itemVarStoreOffset = ReadBigEndian32(data + 14);
        }

        if(!GdefTable_ValidateOffset(glyphClassDefOffset, tableLength, "GlyphClassDef")) {
            return false;
        }

        if(!GdefTable_ValidateOffset(attachListOffset, tableLength, "AttachList")) {
            return false;
        }

        if(!GdefTable_ValidateOffset(ligCaretListOffset, tableLength, "LigCaretList")) {
            return false;
        }

        if(!GdefTable_ValidateOffset(markAttachClassDefOffset, tableLength, "MarkAttachClassDef")) {
            return false;
        }

        if(!GdefTable_ValidateOffset(markGlyphSetsDefOffset, tableLength, "MarkGlyphSetsDef")) {
            return false;
        }

        if(!GdefTable_ValidateOffset(itemVarStoreOffset, tableLength, "ItemVarStore")) {
            return false;
        }

        if(glyphClassDefOffset != 0) {

            const u8* classDefData = data + glyphClassDefOffset;
            const u32 classDefSize = static_cast<u32>(tableLength - glyphClassDefOffset);

            if(!ClassDefTable_Parse(classDefData, classDefSize, numGlyphs, &table.glyphClassDef)) {
                std::printf("Font GDEF error: failed to parse GlyphClassDef.\n");
                return false;
            }

            table.hasGlyphClassDef = true;
        }

        if(attachListOffset != 0) {
            const u8* attachListData = data + attachListOffset;
            const u32 attachListSize = static_cast<u32>(tableLength - attachListOffset);

            if(!AttachList_Parse(attachListData, attachListSize, numGlyphs, &table.attachList)) {
                std::printf("Font GDEF error: failed to parse AttachList.\n");
                return false;
            }

            table.hasAttachList = true;
        }     

        if(markAttachClassDefOffset != 0) {

            const u8* classDefData = data + markAttachClassDefOffset;
            const u32 classDefSize = static_cast<u32>(tableLength - markAttachClassDefOffset);

            if(!ClassDefTable_Parse(classDefData, classDefSize, numGlyphs, &table.markAttachClassDef)) {
                std::printf("Font GDEF error: failed to parse MarkAttachClassDef.\n");
                return false;
            }

            table.hasMarkAttachClassDef = true;
        }

        if(ligCaretListOffset != 0) {
            const u8* ligCaretListData = data + ligCaretListOffset;
            const u32 ligCaretListSize = static_cast<u32>(tableLength - ligCaretListOffset);

            if(!LigCaretList_Parse(ligCaretListData, ligCaretListSize, numGlyphs, &table.ligCaretList)) {
                std::printf("Font GDEF error: failed to parse LigCaretList.\n");
                return false;
            }

            table.hasLigCaretList = true;
        }

        // MarkGlyphSetsDef
        if(markGlyphSetsDefOffset != 0) {
            const u8* markGlyphSetsData = data + markGlyphSetsDefOffset;
            const u32 markGlyphSetsSize = static_cast<u32>(tableLength - markGlyphSetsDefOffset);

            if(!MarkGlyphSetsDef_Parse(markGlyphSetsData, markGlyphSetsSize, numGlyphs, &table.markGlyphSetsDef)) {
                std::printf("Font GDEF error: failed to parse MarkGlyphSetsDef.\n");
                return false;
            }

            table.hasMarkGlyphSetsDef = true;
        }


        // ItemVarStore
        if(itemVarStoreOffset != 0) {
            const u8* itemVariationStoreData = data + itemVarStoreOffset;
            const u32 itemVariationStoreSize = static_cast<u32>(tableLength - itemVarStoreOffset);

            if(!ItemVariationStore_Parse(itemVariationStoreData, itemVariationStoreSize, &table.itemVariationStore)) {
                std::printf("Font GDEF error: failed to parse ItemVariationStore.\n");
                return false;
            }

            table.hasItemVariationStore = true;
        }

        *outTable = std::move(table);
        return true;
    }

}