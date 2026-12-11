#include "item_variation_store.h"

#include <font_endian.h>

namespace Font {

    static bool VariationRegionList_Parse(const u8* tableData, u32 tableSize, VariationRegionList* outList) {
        if(tableData == nullptr || outList == nullptr) {
            return false;
        }

        *outList = {};

        static constexpr u32 kHeaderSize = 4;
        static constexpr u32 kRegionAxisSize = 6;

        if(tableSize < kHeaderSize) {
            std::printf("Font VariationRegionList error: table is too small.\n");
            return false;
        }

        const u16 axisCount = ReadBigEndian16(tableData + 0);
        const u16 regionCount = ReadBigEndian16(tableData + 2);

        const u64 regionSize = static_cast<u64>(axisCount) * kRegionAxisSize;
        const u64 requiredSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(regionCount) * regionSize;

        if(requiredSize > tableSize) {
            std::printf("Font VariationRegionList error: region data extends beyond table bounds.\n");
            return false;
        }

        VariationRegionList list = {};

        list.axisCount = axisCount;
        list.regions.resize(regionCount);

        u64 cursor = kHeaderSize;

        for(u32 regionIndex = 0; regionIndex < regionCount; ++regionIndex) {
            VariationRegion& region = list.regions[regionIndex];

            region.axes.resize(axisCount);

            for(u32 axisIndex = 0; axisIndex < axisCount; ++axisIndex) {
                VariationRegionAxis axis = {};

                axis.startCoord = ReadSignedBigEndian16(tableData + cursor + 0);
                axis.peakCoord = ReadSignedBigEndian16(tableData + cursor + 2);
                axis.endCoord = ReadSignedBigEndian16(tableData + cursor + 4);

                region.axes[axisIndex] = axis;
                cursor += kRegionAxisSize;
            }
        }

        *outList = std::move(list);
        return true;
    }

    static bool ItemVariationData_Parse(const u8* tableData, u32 tableSize, u16 variationRegionCount, ItemVariationData* outData) {
        if(tableData == nullptr || outData == nullptr) {
            return false;
        }

        *outData = {};

        static constexpr u32 kHeaderSize = 6;

        if(tableSize < kHeaderSize) {
            std::printf("Font ItemVariationData error: table is too small.\n");
            return false;
        }

        const u16 itemCount = ReadBigEndian16(tableData + 0);
        const u16 wordDeltaCount = ReadBigEndian16(tableData + 2);
        const u16 regionIndexCount = ReadBigEndian16(tableData + 4);
        const bool longWords = (wordDeltaCount & 0x8000u) != 0;
        const u16 wordCount = wordDeltaCount & 0x7FFFu;

        if(wordCount > regionIndexCount) {
            std::printf(
                "Font ItemVariationData error: word delta count %u exceeds region index count %u.\n",
                wordCount,
                regionIndexCount);

            return false;
        }

        const u64 regionIndexArraySize = static_cast<u64>(regionIndexCount) * 2ull;
        const u64 deltaDataOffset = static_cast<u64>(kHeaderSize) + regionIndexArraySize;

        if(deltaDataOffset > tableSize) {
            std::printf("Font ItemVariationData error: region index array extends beyond table bounds.\n");
            return false;
        }

        ItemVariationData data = {};
        data.present = true;

        data.regionIndexes.resize(regionIndexCount);

        for(u32 index = 0; index < regionIndexCount; ++index) {
            const u16 regionIndex = ReadBigEndian16(tableData + kHeaderSize + index * 2u);

            if(regionIndex >= variationRegionCount) {
                std::printf(
                    "Font ItemVariationData error: region index %u lies outside the VariationRegionList containing %u regions.\n",
                    regionIndex,
                    variationRegionCount);

                return false;
            }

            data.regionIndexes[index] = regionIndex;
        }

        u64 deltaRowSize = 0;

        if(longWords) {
            deltaRowSize = static_cast<u64>(wordCount) * 4ull + static_cast<u64>(regionIndexCount - wordCount) * 2ull;
        }
        else {
            deltaRowSize = static_cast<u64>(wordCount) * 2ull + static_cast<u64>(regionIndexCount - wordCount);
        }

        const u64 deltaDataSize = static_cast<u64>(itemCount) * deltaRowSize;

        if(deltaDataSize > static_cast<u64>(tableSize) - deltaDataOffset) {
            std::printf("Font ItemVariationData error: delta-set data extends beyond table bounds.\n");
            return false;
        }

        data.deltaSets.resize(itemCount);

        u64 cursor = deltaDataOffset;

        for(u32 itemIndex = 0; itemIndex < itemCount; ++itemIndex) {
            ItemVariationDeltaSet& deltaSet = data.deltaSets[itemIndex];

            deltaSet.deltas.resize(regionIndexCount);

            for(u32 deltaIndex = 0; deltaIndex < regionIndexCount; ++deltaIndex) {
                i32 delta = 0;

                if(deltaIndex < wordCount) {
                    if(longWords) {
                        delta = ReadSignedBigEndian32(tableData + cursor);
                        cursor += 4;
                    }
                    else {
                        delta = ReadSignedBigEndian16(tableData + cursor);
                        cursor += 2;
                    }
                }
                else {
                    if(longWords) {
                        delta = ReadSignedBigEndian16(tableData + cursor);
                        cursor += 2;
                    }
                    else {
                        delta = static_cast<i8>(tableData[cursor]);
                        cursor += 1;
                    }
                }

                deltaSet.deltas[deltaIndex] = delta;
            }
        }

        *outData = std::move(data);
        return true;
    }

    bool ItemVariationStore_Parse(const u8* tableData, u32 tableSize, ItemVariationStore* outStore) {
        if(tableData == nullptr || outStore == nullptr) {
            return false;
        }

        *outStore = {};

        static constexpr u32 kHeaderSize = 8;
        static constexpr u16 kSupportedFormat = 1;

        if(tableSize < kHeaderSize) {
            std::printf("Font ItemVariationStore error: table is too small.\n");
            return false;
        }

        const u16 format = ReadBigEndian16(tableData + 0);
        const u32 variationRegionListOffset = ReadBigEndian32(tableData + 2);
        const u16 itemVariationDataCount = ReadBigEndian16(tableData + 6);

        if(format != kSupportedFormat) {
            std::printf("Font ItemVariationStore error: unsupported format %u.\n", format);
            return false;
        }

        const u64 offsetArraySize = static_cast<u64>(itemVariationDataCount) * 4ull;
        const u64 requiredHeaderSize = static_cast<u64>(kHeaderSize) + offsetArraySize;

        if(requiredHeaderSize > tableSize) {
            std::printf("Font ItemVariationStore error: ItemVariationData offset array extends beyond table bounds.\n");
            return false;
        }

        if(variationRegionListOffset == 0 || variationRegionListOffset >= tableSize) {
            std::printf("Font ItemVariationStore error: invalid VariationRegionList offset %u.\n", variationRegionListOffset);
            return false;
        }

        ItemVariationStore store = {};

        if(!VariationRegionList_Parse(tableData + variationRegionListOffset, tableSize - variationRegionListOffset, &store.regionList)) {
            std::printf("Font ItemVariationStore error: failed to parse VariationRegionList.\n");
            return false;
        }

        store.data.resize(itemVariationDataCount);

        const u16 variationRegionCount = static_cast<u16>(store.regionList.regions.size());

        for(u32 dataIndex = 0; dataIndex < itemVariationDataCount; ++dataIndex) {
            const u32 itemVariationDataOffset = ReadBigEndian32(tableData + kHeaderSize + dataIndex * 4u);

            // NULL offsets are valid and mean this outer
            // variation-data index has no subtable.
            if(itemVariationDataOffset == 0) {
                store.data[dataIndex].present = false;
                continue;
            }

            if(itemVariationDataOffset >= tableSize) {
                std::printf(
                    "Font ItemVariationStore error: ItemVariationData %u has invalid offset %u.\n",
                    dataIndex,
                    itemVariationDataOffset);

                return false;
            }

            if(!ItemVariationData_Parse(tableData + itemVariationDataOffset, tableSize - itemVariationDataOffset, variationRegionCount, &store.data[dataIndex])) {
                std::printf("Font ItemVariationStore error: failed to parse ItemVariationData %u.\n", dataIndex);
                return false;
            }
        }

        *outStore = std::move(store);
        return true;
    }

}