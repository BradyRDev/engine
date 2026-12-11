#include "loca_table.h"

#include <font_endian.h>
#include <cstdio>
#include <utility>

namespace Font {

    bool LocaTable_Parse(const FontFile& file, const TableRecord& record, u16 numGlyphs, i16 indexToLocFormat, LocaTable* outTable) {
        if(outTable == nullptr) {
            std::printf("Font loca error: output table is null.\n");
            return false;
        }

        *outTable = {};

        if(file.data == nullptr) {
            std::printf("Font loca error: font file has no data.\n");
            return false;
        }

        if(numGlyphs == 0) {
            std::printf("Font loca error: glyph count is zero.\n");
            return false;
        }

        if(indexToLocFormat != 0 && indexToLocFormat != 1) {
            std::printf("Font loca error: unsupported indexToLocFormat %d.\n", indexToLocFormat);
            return false;
        }

        const u64 tableOffset = record.offset;
        const u64 tableLength = record.length;

        if(tableOffset > file.size || tableLength > file.size - tableOffset) {
            std::printf("Font loca error: table lies outside file bounds.\n");
            return false;
        }

        const u32 entryCount = static_cast<u32>(numGlyphs) + 1u;
        const u32 entrySize = indexToLocFormat == 0 ? 2u : 4u;
        const u64 expectedSize = static_cast<u64>(entryCount) * static_cast<u64>(entrySize);

        if(tableLength < expectedSize) {
            std::printf(
                "Font loca error: table is too small. Expected at least %llu bytes, found %llu bytes.\n",
                static_cast<unsigned long long>(expectedSize),
                static_cast<unsigned long long>(tableLength));

            return false;
        }

        const u8* data = file.data + tableOffset;
        LocaTable table = {};

        table.offsets.resize(entryCount);

        u32 previousOffset = 0;

        for(u32 entryIndex = 0; entryIndex < entryCount; ++entryIndex) {
            u32 glyphOffset = 0;

            if(indexToLocFormat == 0) {
                const u64 entryOffset = static_cast<u64>(entryIndex) * 2ull;
                const u16 shortOffset = ReadBigEndian16(data + entryOffset);

                // Short loca offsets are stored divided by two.
                glyphOffset = static_cast<u32>(shortOffset) * 2u;
            }
            else {
                const u64 entryOffset = static_cast<u64>(entryIndex) * 4ull;
                glyphOffset = ReadBigEndian32(data + entryOffset);
            }

            if(entryIndex > 0 && glyphOffset < previousOffset) {
                std::printf(
                    "Font loca error: offset %u at entry %u is smaller than previous offset %u.\n",
                    glyphOffset,
                    entryIndex,
                    previousOffset);

                return false;
            }

            table.offsets[entryIndex] = glyphOffset;
            previousOffset = glyphOffset;
        }

        *outTable = std::move(table);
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