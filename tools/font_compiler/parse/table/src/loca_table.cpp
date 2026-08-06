#include "loca_table.h"

#include "font_endian.h"

#include <utility>
#include <cstdio>

namespace Font {

	bool LocaTable_Parse(const FontFile& file, ParseResult* result){

        if(result == nullptr) {
            std::printf("Font loca error: parse result is null.\n");
            return false;
        }

        result->loca = {};

        if(file.data == nullptr) {
            std::printf("Font loca error: font file has no data.\n");
            return false;
        }

        const TableRecord* locaRecord = FindTable(*result, kTagLoca);

        if(locaRecord == nullptr) {
            std::printf("Font loca error: required 'loca' table is missing.\n");
            return false;
        }

        const TableRecord* glyfRecord = FindTable(*result, MakeTag('g', 'l', 'y', 'f'));

        if(glyfRecord == nullptr) {
            std::printf("Font loca error: required 'glyf' table is missing.\n");
            return false;
        }

        const i16 indexToLocFormat = result->font.head.indexToLocFormat;
        const u16 numGlyphs = result->font.maxp.numGlyphs;

        if(indexToLocFormat != 0 && indexToLocFormat != 1) {
            std::printf("Font loca error: unsupported indexToLocFormat %d.\n", static_cast<int>(indexToLocFormat));
            return false;
        }

        if(numGlyphs == 0) {
            std::printf("Font loca error: font contains zero glyphs.\n");
            return false;
        }

        const u32 entryCount = static_cast<u32>(numGlyphs) + 1u;
        const u32 entrySize = indexToLocFormat == 0 ? 2u : 4u;
        const u64 requiredSize = static_cast<u64>(entryCount) * static_cast<u64>(entrySize);

        if(requiredSize > locaRecord->length) {
            std::printf(
                "Font loca error: table is too small. Expected at least %llu bytes, found %u.\n",
                static_cast<unsigned long long>(requiredSize),
                locaRecord->length);

            return false;
        }

        const u64 tableOffset = locaRecord->offset;

        if(tableOffset > file.size || requiredSize > file.size - tableOffset) {
            std::printf("Font loca error: table lies outside file bounds.\n");
            return false;
        }

        const u8* data = file.data + locaRecord->offset;

        LocaTable table = {};
        table.offsets.resize(entryCount);

        u32 previousOffset = 0;

        for(u32 entryIndex = 0; entryIndex < entryCount; ++entryIndex) {
            u32 glyphOffset = 0;

            if(indexToLocFormat == 0) {
                const u64 byteOffset = static_cast<u64>(entryIndex) * 2u;
                const u16 storedOffset = ReadBigEndian16(data + byteOffset);

                // Short loca entries store the glyph offset
                // divided by two.
                glyphOffset = static_cast<u32>(storedOffset) * 2u;
            }
            else {
                const u64 byteOffset = static_cast<u64>(entryIndex) * 4u;
                glyphOffset = ReadBigEndian32(data + byteOffset);
            }

            if(entryIndex > 0 && glyphOffset < previousOffset) {
                std::printf(
                    "Font loca error: offsets decrease at entry %u. "
                    "Previous offset is %u, current offset is %u.\n",
                    entryIndex,
                    previousOffset,
                    glyphOffset);

                return false;
            }

            if(glyphOffset > glyfRecord->length) {
                std::printf(
                    "Font loca error: entry %u points beyond the "
                    "'glyf' table. Offset is %u, table length is %u.\n",
                    entryIndex,
                    glyphOffset,
                    glyfRecord->length);

                return false;
            }

            table.offsets[entryIndex] = glyphOffset;
            previousOffset = glyphOffset;
        }

        result->loca = std::move(table);

        return true;
	}

	bool LocaTable_GetGlyphRange(const LocaTable& table, u32 glyphIndex, u32* outOffset, u32* outLength) {

		if(outOffset == nullptr || outLength == nullptr) {
			return false;
		}

		const u64 nextEntry =static_cast<u64>(glyphIndex) + 1u;

		if(nextEntry >= table.offsets.size()) {
			return false;
		}

		const u32 startOffset = table.offsets[glyphIndex];

		const u32 endOffset = table.offsets[nextEntry];

		if(endOffset < startOffset) {
			return false;
		}

		*outOffset = startOffset;
		*outLength = endOffset - startOffset;

		return true;
	}

}