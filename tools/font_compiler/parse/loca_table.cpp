#include "loca_table.h"

#include "font_endian.h"
#include <core/log.h>

#include <utility>

namespace Font {

	bool FontLocaTable_Parse(
		const u8* fileData,
		u64 fileSize,
		const FontTableRecord& locaRecord,
		const FontTableRecord& glyfRecord,
		u16 indexToLoc,
		u16 numGlyphs,
		Memory::Allocator* allocator,
		FontLocaTable* outTable) {

		if(fileData == nullptr) {
			CORE_LOG_ERROR("FontLocaTable_Parse failed: fileData is null.");
			return false;
		}

		if(outTable == nullptr) {
			CORE_LOG_ERROR("FontLocaTable_Parse failed: outTable is null.");
			return false;
		}

		if(indexToLoc != 0 && indexToLoc != 1) {
			CORE_LOG_ERROR( "FontLocaTable_Parse failed: invalid indexToLocFormat %d.", static_cast<int>(indexToLoc));
			return false;
		}

		const u32 entryCount = static_cast<u32>(numGlyphs) + 1u;
		const u32 entrySize = indexToLoc == 0 ? 2u : 4u;
		const u64 requiredSize = static_cast<u64>(entryCount) * static_cast<u64>(entrySize);

		if(requiredSize > locaRecord.length) {
			CORE_LOG_ERROR(
				"FontLocaTable_Parse failed: loca table is too small. Required=%llu Actual=%u",
				static_cast<unsigned long long>(requiredSize),
				static_cast<unsigned int>(locaRecord.length)
			);

			return false;
		}

		const u64 tableOffset = static_cast<u64>(locaRecord.offset);

		if(tableOffset > fileSize || requiredSize > fileSize - tableOffset) {
			CORE_LOG_ERROR("FontLocaTable_Parse failed: loca data extends beyond the font file.");
			return false;
		}

		FontLocaTable result = {};

		result.offsets.setAllocator(allocator);
		result.offsets.resize(entryCount);

		const u8* locaData = fileData + locaRecord.offset;
		u32 previousOffset = 0;

		for(u32 entryIndex = 0;
			entryIndex < entryCount;
			++entryIndex) {
			u32 glyphOffset = 0;

			if(indexToLoc == 0) {

				const u64 byteOffset = static_cast<u64>(entryIndex) * 2u;
				const u16 storedOffset = ReadBigEndian16(locaData + byteOffset);

				// Short format stores the actual byte offset divided by two.
				glyphOffset = static_cast<u32>(storedOffset) * 2u;
			}
			else {
				const u64 byteOffset = static_cast<u64>(entryIndex) * 4u;
				glyphOffset = ReadBigEndian32(locaData + byteOffset);
			}

			if(entryIndex > 0 &&
				glyphOffset < previousOffset) {
				CORE_LOG_ERROR(
					"FontLocaTable_Parse failed: loca offsets decrease at entry %u. Previous=%u Current=%u",
					static_cast<unsigned int>(entryIndex),
					static_cast<unsigned int>(previousOffset),
					static_cast<unsigned int>(glyphOffset)
				);

				return false;
			}

			if(glyphOffset > glyfRecord.length) {
				CORE_LOG_ERROR(
					"FontLocaTable_Parse failed: loca entry %u points beyond the glyf table. Offset=%u glyfLength=%u",
					static_cast<unsigned int>(entryIndex),
					static_cast<unsigned int>(glyphOffset),
					static_cast<unsigned int>(glyfRecord.length)
				);

				return false;
			}

			result.offsets[entryIndex] = glyphOffset;
			previousOffset = glyphOffset;
		}

		*outTable = std::move(result);
		return true;
	}

	bool FontLocaTable_GetGlyphRange(const FontLocaTable& table, u32 glyphIndex, u32* outOffset, u32* outLength) {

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