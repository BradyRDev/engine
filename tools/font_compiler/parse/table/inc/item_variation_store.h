#ifndef FONT_ITEM_VARIATION_STORE_H_
#define FONT_ITEM_VARIATION_STORE_H_

#include <font_types.h>

#include <core/array.h>

namespace Font {

    struct VariationRegionAxis {
        i16 startCoord = 0;
        i16 peakCoord = 0;
        i16 endCoord = 0;
    };

    struct VariationRegion {
        Container::Array<VariationRegionAxis> axes;
    };

    struct VariationRegionList {
        u16 axisCount = 0;
        Container::Array<VariationRegion> regions;
    };

    struct ItemVariationDeltaSet {
        Container::Array<i32> deltas;
    };

    struct ItemVariationData {
        bool present = false;

        Container::Array<u16> regionIndexes;
        Container::Array<ItemVariationDeltaSet> deltaSets;
    };

    struct ItemVariationStore {
        VariationRegionList regionList = {};
        Container::Array<ItemVariationData> data;
    };

    bool ItemVariationStore_Parse(const u8* tableData, u32 tableSize, ItemVariationStore* outStore);

}

#endif