#include "cmap_table.h"

#include <font_endian.h>
#include <cstdio>
#include <utility>

namespace Font {

	static constexpr u32 kCmapHeaderSize = 4;
	static constexpr u32 kCmapEncodingRecordSize = 8;

    static i32 GetRecordScore(const CmapEncodingRecord& record) {
        // Windows full Unicode.
        if(record.platformId == 3 && record.encodingId == 10 && record.format == 12) {
            return 400;
        }

        // Unicode-platform full Unicode.
        if(record.platformId == 0 && record.format == 12) {
            return 300;
        }

        // Windows Unicode BMP.
        if(record.platformId == 3 && record.encodingId == 1 && record.format == 4) {
            return 200;
        }

        // Unicode-platform BMP.
        if(record.platformId == 0 && record.format == 4) {
            return 100;
        }

        return -1;
    }

    static bool SelectBestRecord(const CmapTable& table, u32* outRecordIndex) {
        if(outRecordIndex == nullptr) {
            return false;
        }

        i32 bestScore = -1;
        u32 bestIndex = 0;

        for(u32 i = 0; i < table.encodingRecords.size(); ++i) {
            const i32 score =GetRecordScore(table.encodingRecords[i]);

            if(score > bestScore) {
                bestScore = score;
                bestIndex = i;
            }
        }

        if(bestScore < 0) {
            return false;
        }

        *outRecordIndex = bestIndex;
        return true;
    }

    static bool ParseFormat12(const u8* subtableData, u64 availableSize, u16 numGlyphs, CmapTable* table) {
        constexpr u32 kFormat12HeaderSize = 16;
        constexpr u32 kFormat12GroupSize = 12;

        if(subtableData == nullptr || table == nullptr) {
            return false;
        }

        if(availableSize < kFormat12HeaderSize) {
            std::printf("Font cmap error: Format 12 subtable is too small.\n");
            return false;
        }

        const u16 format = ReadBigEndian16(subtableData + 0);
        const u16 reserved = ReadBigEndian16(subtableData + 2);
        const u32 length = ReadBigEndian32(subtableData + 4);
        const u32 language = ReadBigEndian32(subtableData + 8);
        const u32 numGroups = ReadBigEndian32(subtableData + 12);

        if(format != 12) {
            std::printf("Font cmap error: expected Format 12, found %u.\n", format);
            return false;
        }

        if(reserved != 0) {
            std::printf("Font cmap error: Format 12 reserved field is not zero.\n");
            return false;
        }

        if(length < kFormat12HeaderSize || length > availableSize) {
            std::printf("Font cmap error: invalid Format 12 length %u.\n", length);
            return false;
        }

        const u64 requiredSize = static_cast<u64>(kFormat12HeaderSize) + static_cast<u64>(numGroups) * kFormat12GroupSize;

        if(requiredSize > length) {
            std::printf("Font cmap error: Format 12 groups extend beyond the subtable.\n");
            return false;
        }

        (void)language;

        for(u32 groupIndex = 0; groupIndex < numGroups; ++groupIndex) {
            const u64 groupOffset = kFormat12HeaderSize + static_cast<u64>(groupIndex) * kFormat12GroupSize;

            const u8* groupData = subtableData + groupOffset;

            const u32 startCharCode = ReadBigEndian32(groupData + 0);
            const u32 endCharCode = ReadBigEndian32(groupData + 4);
            const u32 startGlyphId = ReadBigEndian32(groupData + 8);

            if(startCharCode > endCharCode) {
                std::printf("Font cmap error: Format 12 group %u has a reversed code-point range.\n", groupIndex);
                return false;
            }

            if(endCharCode > 0x10FFFFu) {
                std::printf("Font cmap error: Format 12 group %u contains an invalid Unicode code point.\n", groupIndex);
                return false;
            }

            const u64 mappingCount = static_cast<u64>(endCharCode) - static_cast<u64>(startCharCode) + 1ull;
            const u64 lastGlyphId = static_cast<u64>(startGlyphId) + mappingCount - 1ull;

            if(lastGlyphId >= numGlyphs) {
                std::printf(
                    "Font cmap error: Format 12 group %u references glyph %llu, but the font has %u glyphs.\n",
                    groupIndex,
                    static_cast<unsigned long long>(lastGlyphId),
                    numGlyphs);

                return false;
            }

            for(u32 codePoint = startCharCode; codePoint <= endCharCode; ++codePoint) {
                CmapMapping mapping = {};

                mapping.codePoint = codePoint;
                mapping.glyphIndex = startGlyphId + (codePoint - startCharCode);

                table->mappings.push_back(mapping);

                // Prevent wrapping when endCharCode is UINT32_MAX.
                // Unicode validation above currently makes this unreachable,
                // but this keeps the loop safe.
                if(codePoint == endCharCode) {
                    break;
                }
            }
        }

        return true;
    }

    static bool ParseFormat4(const u8* subtableData, u64 availableSize, u16 numGlyphs, CmapTable* table) {
        static constexpr u32 kFormat4HeaderSize = 14;

        if(subtableData == nullptr || table == nullptr) {
            return false;
        }

        if(availableSize < kFormat4HeaderSize) {
            std::printf("Font cmap error: Format 4 subtable is too small.\n");
            return false;
        }

        const u16 format = ReadBigEndian16(subtableData + 0);
        const u16 length = ReadBigEndian16(subtableData + 2);
        const u16 language = ReadBigEndian16(subtableData + 4);
        const u16 segCountX2 = ReadBigEndian16(subtableData + 6);

        if(format != 4) {
            std::printf("Font cmap error: expected Format 4, found %u.\n", format);
            return false;
        }

        if(length < kFormat4HeaderSize || length > availableSize) {
            std::printf("Font cmap error: invalid Format 4 length %u.\n", length);
            return false;
        }

        if(segCountX2 == 0 || (segCountX2 & 1u) != 0) {
            std::printf("Font cmap error: invalid Format 4 segCountX2 value %u.\n", segCountX2);
            return false;
        }

        const u32 segCount = static_cast<u32>(segCountX2) / 2u;

        // Header:
        //   format, length, language, segCountX2,
        //   searchRange, entrySelector, rangeShift
        //
        // Arrays:
        //   endCode[segCount]
        //   reservedPad
        //   startCode[segCount]
        //   idDelta[segCount]
        //   idRangeOffset[segCount]

        const u64 endCodeOffset = kFormat4HeaderSize;
        const u64 reservedPadOffset = endCodeOffset + static_cast<u64>(segCount) * 2ull;
        const u64 startCodeOffset = reservedPadOffset + 2ull;
        const u64 idDeltaOffset = startCodeOffset + static_cast<u64>(segCount) * 2ull;
        const u64 idRangeOffsetOffset = idDeltaOffset + static_cast<u64>(segCount) * 2ull;
        const u64 glyphIdArrayOffset = idRangeOffsetOffset + static_cast<u64>(segCount) * 2ull;

        if(glyphIdArrayOffset > length) {
            std::printf("Font cmap error: Format 4 segment arrays extend beyond the subtable.\n");
            return false;
        }

        const u16 reservedPad = ReadBigEndian16(subtableData + reservedPadOffset);

        if(reservedPad != 0) {
            std::printf("Font cmap error: Format 4 reservedPad is not zero.\n");
            return false;
        }

        (void)language;

        u16 previousEndCode = 0;

        for(u32 segmentIndex = 0; segmentIndex < segCount; ++segmentIndex) {
            const u64 segmentByteOffset = static_cast<u64>(segmentIndex) * 2ull;

            const u16 endCode = ReadBigEndian16(subtableData + endCodeOffset + segmentByteOffset);
            const u16 startCode = ReadBigEndian16(subtableData + startCodeOffset + segmentByteOffset);
            const i16 idDelta = ReadSignedBigEndian16(subtableData + idDeltaOffset + segmentByteOffset);
            const u16 idRangeOffset = ReadBigEndian16(subtableData + idRangeOffsetOffset + segmentByteOffset);

            if(startCode > endCode) {
                std::printf("Font cmap error: Format 4 segment %u has a reversed character range.\n", segmentIndex);
                return false;
            }

            if(segmentIndex > 0 && endCode < previousEndCode) {
                std::printf("Font cmap error: Format 4 endCode values are not sorted at segment %u.\n", segmentIndex);
                return false;
            }

            for(u32 codePoint = startCode; codePoint <= endCode; ++codePoint) {
                u16 glyphIndex = 0;

                if(idRangeOffset == 0) {
                    // Arithmetic is intentionally modulo 65536.
                    glyphIndex = static_cast<u16>(codePoint + static_cast<i32>(idDelta));
                }
                else {
                    // idRangeOffset is measured from the address of
                    // this segment's own idRangeOffset word.
                    const u64 rangeOffsetWord = idRangeOffsetOffset + segmentByteOffset;
                    const u64 glyphIndexOffset = rangeOffsetWord + static_cast<u64>(idRangeOffset) + static_cast<u64>(codePoint - startCode) * 2ull;

                    if(glyphIndexOffset > length || 2ull > length - glyphIndexOffset) {
                        std::printf("Font cmap error : Format 4 segment % u references glyph data outside the subtable.\n", segmentIndex);
                        return false;
                    }

                    glyphIndex = ReadBigEndian16(subtableData + glyphIndexOffset);

                    // A zero entry stays zero. idDelta is only applied
                    // to nonzero glyph IDs read from glyphIdArray.
                    if(glyphIndex != 0) {
                        glyphIndex = static_cast<u16>(static_cast<u32>(glyphIndex) + static_cast<i32>(idDelta));
                    }
                }

                // Glyph zero represents the missing-glyph mapping.
                // Do not add it to our normalized list.
                if(glyphIndex != 0) {
                    if(glyphIndex >= numGlyphs) {
                        std::printf("Font cmap error: Format 4 maps U+%04X to glyph %u, but the font has %u glyphs.\n",
                            codePoint,
                            glyphIndex,
                            numGlyphs);

                        return false;
                    }

                    CmapMapping mapping = {};
                    mapping.codePoint = codePoint;
                    mapping.glyphIndex = glyphIndex;

                    table->mappings.push_back(mapping);
                }

                if(codePoint == endCode) {
                    break;
                }
            }

            previousEndCode = endCode;
        }

        return true;
    }

	bool CmapTable_Parse(const FontFile& file, ParseResult* result) {

        if(result == nullptr) {
            std::printf("Font cmap error: parse result is null.\n");
            return false;
        }

        result->font.cmap = {};

        if(file.data == nullptr) {
            std::printf("Font cmap error: font file has no data.\n");
            return false;
        }

        const TableRecord* record = FindTable(*result, kTagCmap);

        if(record == nullptr) {
            std::printf("Font cmap error: required 'cmap' table is missing.\n");
            return false;
        }

        const u64 tableOffset = record->offset;
        const u64 tableLength = record->length;

        if(tableOffset > file.size || tableLength > file.size - tableOffset) {
            std::printf("Font cmap error: table lies outside file bounds.\n");
            return false;
        }

        if(tableLength < kCmapHeaderSize) {
            std::printf("Font cmap error: table is too small for its header.\n");
            return false;
        }

        const u8* tableData = file.data + tableOffset;

        CmapTable table = {};

        table.version = ReadBigEndian16(tableData + 0);
        const u16 numTables = ReadBigEndian16(tableData + 2);

        if(table.version != 0) {
            std::printf("Font cmap error: unsupported table version %u.\n", table.version);
            return false;
        }

        if(numTables == 0) {
            std::printf("Font cmap error: table contains no encoding records.\n");
            return false;
        }

        const u64 encodingRecordsSize = static_cast<u64>(numTables) * kCmapEncodingRecordSize;
        const u64 requiredSize = kCmapHeaderSize + encodingRecordsSize;

        if(requiredSize > tableLength) {
            std::printf("Font cmap error: encoding records extend beyond the cmap table.\n");
            return false;
        }

        table.encodingRecords.resize(numTables);

        for(u32 recordIndex = 0; recordIndex < numTables; ++recordIndex) {

            const u64 encodingRecordOffset = kCmapHeaderSize + static_cast<u64>(recordIndex) * kCmapEncodingRecordSize;
            const u8* encodingRecordData = tableData + encodingRecordOffset;

            CmapEncodingRecord encodingRecord = {};

            encodingRecord.platformId = ReadBigEndian16(encodingRecordData + 0);
            encodingRecord.encodingId = ReadBigEndian16(encodingRecordData + 2);
            encodingRecord.offset = ReadBigEndian32(encodingRecordData + 4);

            // Every cmap subtable begins with a u16 format.
            if(encodingRecord.offset > tableLength || 2u > tableLength - encodingRecord.offset) {
                std::printf(
                    "Font cmap error: encoding record %u points "
                    "outside the cmap table. Offset=%u Length=%u\n",
                    recordIndex,
                    encodingRecord.offset,
                    record->length);

                return false;
            }

            const u8* subtableData = tableData + encodingRecord.offset;
            encodingRecord.format = ReadBigEndian16(subtableData);
            table.encodingRecords[recordIndex] = encodingRecord;
        }

        u32 selectedRecordIndex = 0;

        if(!SelectBestRecord(table, &selectedRecordIndex)) {
            std::printf("Font cmap error: no supported Unicode encoding record was found.\n");
            return false;
        }

        const CmapEncodingRecord& selectedRecord = table.encodingRecords[selectedRecordIndex];

        table.selectedRecordIndex = selectedRecordIndex;
        table.selectedFormat = selectedRecord.format;

        const u8* selectedSubtableData = tableData + selectedRecord.offset;
        const u64 selectedSubtableSize = tableLength - selectedRecord.offset;

        if(selectedRecord.format == 12) {
            if(!ParseFormat12(
                selectedSubtableData,
                selectedSubtableSize,
                result->font.maxp.numGlyphs,
                &table)) {
                return false;
            }
        }
        else if(selectedRecord.format == 4) {
            if(!ParseFormat4(
                selectedSubtableData,
                selectedSubtableSize,
                result->font.maxp.numGlyphs,
                &table)) {
                return false;
            }
        }
        else {
            std::printf("Font cmap error: selected cmap format %u is not implemented yet.\n", selectedRecord.format);
            return false;
        }

        result->font.cmap = std::move(table);
        return true;
	}

    bool CmapTable_FindGlyph(const CmapTable& table, u32 codePoint, u32* outGlyphIndex) {
        if(outGlyphIndex == nullptr) {
            return false;
        }

        *outGlyphIndex = 0;

        for(const CmapMapping& mapping : table.mappings) {
            if(mapping.codePoint == codePoint) {
                *outGlyphIndex = mapping.glyphIndex;
                return true;
            }
        }

        return false;
    }
}