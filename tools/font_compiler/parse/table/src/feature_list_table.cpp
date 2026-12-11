#include "feature_list_table.h"

#include <font_endian.h>
#include <cstdio>

namespace Font {

    static bool FeatureTable_Parse(const u8* tableData, u32 tableSize, FeatureTable* outTable) {
        if(tableData == nullptr || outTable == nullptr) {
            return false;
        }

        *outTable = {};

        static constexpr u32 kHeaderSize = 4;

        if(tableSize < kHeaderSize) {
            std::printf("Font FeatureTable error: table is too small.\n");
            return false;
        }

        const u16 featureParamsOffset = ReadBigEndian16(tableData + 0);
        const u16 lookupIndexCount = ReadBigEndian16(tableData + 2);
        const u64 requiredSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(lookupIndexCount) * 2ull;

        if(requiredSize > tableSize) {
            std::printf("Font FeatureTable error: lookup index array extends beyond table bounds.\n");
            return false;
        }

        if(featureParamsOffset != 0 && featureParamsOffset >= tableSize) {
            std::printf("Font FeatureTable error: FeatureParams offset lies outside table bounds.\n");
            return false;
        }

        FeatureTable table = {};

        table.featureParamsOffset = featureParamsOffset;
        table.lookupListIndexes.resize(lookupIndexCount);

        for(u32 index = 0; index < lookupIndexCount; ++index) {
            table.lookupListIndexes[index] = ReadBigEndian16(tableData + kHeaderSize + index * 2u);
        }

        *outTable = std::move(table);
        return true;
    }

    bool FeatureList_Parse(const u8* tableData, u32 tableSize, FeatureList* outList) {
        if(tableData == nullptr || outList == nullptr) {
            return false;
        }

        *outList = {};

        static constexpr u32 kHeaderSize = 2;
        static constexpr u32 kFeatureRecordSize = 6;

        if(tableSize < kHeaderSize) {
            std::printf("Font FeatureList error: table is too small.\n");
            return false;
        }

        const u16 featureCount = ReadBigEndian16(tableData + 0);
        const u64 requiredHeaderSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(featureCount) * kFeatureRecordSize;

        if(requiredHeaderSize > tableSize) {
            std::printf("Font FeatureList error: FeatureRecord array extends beyond table bounds.\n");
            return false;
        }

        FeatureList list = {};

        list.features.resize(featureCount);

        for(u32 index = 0; index < featureCount; ++index) {
            const u8* recordData = tableData + kHeaderSize + index * kFeatureRecordSize;

            const u32 tag = ReadBigEndian32(recordData + 0);
            const u16 featureOffset = ReadBigEndian16(recordData + 4);

            if(featureOffset == 0 || featureOffset >= tableSize) {
                char tagString[5] = {};

                FontTag_ToString(tag, tagString);

                std::printf(
                    "Font FeatureList error: feature '%s' has invalid offset %u.\n",
                    tagString,
                    featureOffset);

                return false;
            }

            FeatureRecord& record = list.features[index];

            record.tag = tag;

            if(!FeatureTable_Parse(tableData + featureOffset, tableSize - featureOffset, &record.feature)) {
                char tagString[5] = {};

                FontTag_ToString(tag, tagString);

                std::printf("Font FeatureList error: failed to parse feature '%s'.\n", tagString);
                return false;
            }
        }

        *outList = std::move(list);
        return true;
    }

}