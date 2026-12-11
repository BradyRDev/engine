#ifndef FONT_FEATURE_LIST_TABLE_H_
#define FONT_FEATURE_LIST_TABLE_H_

#include <font_types.h>
#include <core/array.h>

namespace Font {

    struct FeatureTable {
        u16 featureParamsOffset = 0;
        Container::Array<u16> lookupListIndexes;
    };

    struct FeatureRecord {
        u32 tag = 0;
        FeatureTable feature = {};
    };

    struct FeatureList {
        Container::Array<FeatureRecord> features;
    };

    bool FeatureList_Parse(const u8* tableData, u32 tableSize, FeatureList* outList);

}

#endif