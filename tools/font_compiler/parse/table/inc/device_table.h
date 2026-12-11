#ifndef FONT_DEVICE_TABLE_H_
#define FONT_DEVICE_TABLE_H_

#include <font_types.h>

#include <core/array.h>

namespace Font {

    enum class DeviceTableType : u8 {
        Device,
        VariationIndex
    };

    struct DeviceTable {
        DeviceTableType type = DeviceTableType::Device;

        // Device table
        u16 startSize = 0;
        u16 endSize = 0;
        Container::Array<i8> deltas;

        // VariationIndex
        u16 outerIndex = 0;
        u16 innerIndex = 0;
    };

    bool DeviceTable_Parse(const u8* tableData, u32 tableSize, DeviceTable* outTable);

}

#endif