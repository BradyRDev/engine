#include "lookup_list_table.h"

#include <font_endian.h>
#include <cstdio>

namespace Font {

    static bool LookupTable_Parse(const u8* tableData, u32 tableSize, LookupTable* outTable) {
        if(tableData == nullptr || outTable == nullptr) {
            return false;
        }

        *outTable = {};

        static constexpr u32 kHeaderSize = 6;

        if(tableSize < kHeaderSize) {
            std::printf("Font LookupTable error: table is too small.\n");
            return false;
        }

        const u16 lookupType = ReadBigEndian16(tableData + 0);
        const u16 lookupFlag = ReadBigEndian16(tableData + 2);
        const u16 subTableCount = ReadBigEndian16(tableData + 4);

        const bool hasMarkFilteringSet = (lookupFlag & kLookupFlagUseMarkFilteringSet) != 0;

        u64 requiredSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(subTableCount) * 2ull;

        if(hasMarkFilteringSet) {
            requiredSize += 2ull;
        }

        if(requiredSize > tableSize) {
            std::printf("Font LookupTable error: subtable offset array extends beyond table bounds.\n");
            return false;
        }

        LookupTable table = {};

        table.lookupType = lookupType;
        table.resolvedLookupType = lookupType;
        table.lookupFlag = lookupFlag;
        table.subTableOffsets.resize(subTableCount);

        for(u32 index = 0; index < subTableCount; ++index) {
            const u16 subTableOffset = ReadBigEndian16(tableData + kHeaderSize + index * 2u);

            if(subTableOffset == 0 || subTableOffset >= tableSize) {
                std::printf(
                    "Font LookupTable error: subtable %u has invalid offset %u.\n",
                    index,
                    subTableOffset);

                return false;
            }

            table.subTableOffsets[index] = subTableOffset;
        }

        if(hasMarkFilteringSet) {
            const u32 markFilteringSetOffset = kHeaderSize + static_cast<u32>(subTableCount) * 2u;
            table.markFilteringSet = ReadBigEndian16(tableData + markFilteringSetOffset);
            table.hasMarkFilteringSet = true;
        }

        *outTable = std::move(table);
        return true;
    }

    bool LookupList_Parse(const u8* tableData, u32 tableSize, LookupList* outList) {
        if(tableData == nullptr || outList == nullptr) {
            return false;
        }

        *outList = {};

        static constexpr u32 kHeaderSize = 2;

        if(tableSize < kHeaderSize) {
            std::printf("Font LookupList error: table is too small.\n");
            return false;
        }

        const u16 lookupCount = ReadBigEndian16(tableData + 0);
        const u64 requiredHeaderSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(lookupCount) * 2ull;

        if(requiredHeaderSize > tableSize) {
            std::printf("Font LookupList error: lookup offset array extends beyond table bounds.\n");
            return false;
        }

        LookupList list = {};
        list.lookups.resize(lookupCount);

        for(u32 index = 0; index < lookupCount; ++index) {
            const u16 lookupOffset = ReadBigEndian16(tableData + kHeaderSize + index * 2u);

            if(lookupOffset == 0 || lookupOffset >= tableSize) {
                std::printf(
                    "Font LookupList error: lookup %u has invalid offset %u.\n",
                    index,
                    lookupOffset);

                return false;
            }

            if(!LookupTable_Parse(tableData + lookupOffset, tableSize - lookupOffset, &list.lookups[index])) {
                std::printf("Font LookupList error: failed to parse lookup %u.\n", index);
                return false;
            }

            list.lookups[index].sourceOffset = lookupOffset;
        }

        *outList = std::move(list);
        return true;
    }

}