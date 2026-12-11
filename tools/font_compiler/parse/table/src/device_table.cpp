#include "device_table.h"

#include <font_endian.h>

#include <cstdio>

namespace Font {

    bool DeviceTable_Parse(const u8* tableData, u32 tableSize, DeviceTable* outTable) {
        if(tableData == nullptr || outTable == nullptr) {
            return false;
        }

        *outTable = {};

        static constexpr u32 kHeaderSize = 6;
        static constexpr u16 kVariationIndexFormat = 0x8000;

        if(tableSize < kHeaderSize) {
            std::printf("Font Device table error: table is too small.\n");
            return false;
        }

        const u16 value0 = ReadBigEndian16(tableData + 0);
        const u16 value1 = ReadBigEndian16(tableData + 2);
        const u16 deltaFormat = ReadBigEndian16(tableData + 4);

        // --------------------------------------------------------
        // VariationIndex
        // --------------------------------------------------------

        if(deltaFormat == kVariationIndexFormat) {
            outTable->type = DeviceTableType::VariationIndex;
            outTable->outerIndex = value0;
            outTable->innerIndex = value1;

            return true;
        }

        // --------------------------------------------------------
        // Device table
        // --------------------------------------------------------

        if(deltaFormat < 1 || deltaFormat > 3) {
            std::printf("Font Device table error: unsupported delta format 0x%04X.\n", deltaFormat);
            return false;
        }

        const u16 startSize = value0;
        const u16 endSize = value1;

        if(startSize > endSize) {
            std::printf(
                "Font Device table error: startSize %u exceeds endSize %u.\n",
                startSize,
                endSize);

            return false;
        }

        u32 bitsPerDelta = 0;

        switch(deltaFormat) {
            case 1:
                bitsPerDelta = 2;
                break;

            case 2:
                bitsPerDelta = 4;
                break;

            case 3:
                bitsPerDelta = 8;
                break;
        }

        const u32 deltaCount = static_cast<u32>(endSize - startSize) + 1u;
        const u64 totalBits = static_cast<u64>(deltaCount) * static_cast<u64>(bitsPerDelta);
        const u64 wordCount = (totalBits + 15ull) / 16ull;
        const u64 requiredSize = static_cast<u64>(kHeaderSize) + wordCount * 2ull;

        if(requiredSize > tableSize) {
            std::printf("Font Device table error: packed delta data extends beyond table bounds.\n");
            return false;
        }

        DeviceTable table = {};

        table.type = DeviceTableType::Device;
        table.startSize = startSize;
        table.endSize = endSize;
        table.deltas.resize(deltaCount);

        const u32 valuesPerWord = 16u / bitsPerDelta;
        const u32 valueMask = (1u << bitsPerDelta) - 1u;
        const u32 signBit = 1u << (bitsPerDelta - 1u);
        u32 deltaIndex = 0;

        for(u32 wordIndex = 0; wordIndex < wordCount; ++wordIndex) {
            const u16 packedWord = ReadBigEndian16(tableData + kHeaderSize + wordIndex * 2u);

            for(u32 valueIndex = 0; valueIndex < valuesPerWord && deltaIndex < deltaCount; ++valueIndex) {
                const u32 shift = 16u - bitsPerDelta * (valueIndex + 1u);

                const u32 raw = (packedWord >> shift) & valueMask;
                i32 delta = 0;

                if((raw & signBit) != 0) {
                    delta = static_cast<i32>(raw) - static_cast<i32>(1u << bitsPerDelta);
                }
                else {
                    delta = static_cast<i32>(raw);
                }

                table.deltas[deltaIndex++] = static_cast<i8>(delta);
            }
        }

        *outTable = std::move(table);
        return true;
    }


}