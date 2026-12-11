#include "font_bitmap.h"
#include <font_rasterizer.h>

#include<core/types.h>

namespace Font {

    static constexpr u32 BMP_FILE_HEADER_SIZE = 14;
    static constexpr u32 BMP_INFO_HEADER_SIZE = 40;

    static constexpr u32 BMP_PALETTE_ENTRIES = 256;
    static constexpr u32 BMP_PALETTE_SIZE = 256 * 4;

    static constexpr u32 BMP_PIXEL_OFFSET = BMP_FILE_HEADER_SIZE + BMP_INFO_HEADER_SIZE + BMP_PALETTE_SIZE;

    static bool WriteU16(FILE* file, u16 value) {
        const u8 bytes[2] = {static_cast<u8>(value), static_cast<u8>(value >> 8) };
        return std::fwrite(bytes, 1, 2, file) == 2;
    }

    static bool WriteU32(FILE* file, u32 value) {
        const u8 bytes[4] = {
            static_cast<u8>(value),
            static_cast<u8>(value >> 8),
            static_cast<u8>(value >> 16),
            static_cast<u8>(value >> 24)
        };

        return std::fwrite(bytes, 1, 4, file) == 4;
    }

    static bool WriteFileHeader(FILE* file, u32 fileSize) {
        return
            WriteU16(file, 0x4D42) &&          // BM
            WriteU32(file, fileSize) &&
            WriteU16(file, 0) &&               // Reserved
            WriteU16(file, 0) &&               // Reserved
            WriteU32(file, BMP_PIXEL_OFFSET);
    }

    static bool WriteInfoHeader(FILE* file, u32 width, u32 height, u32 imageSize) {
        return
            WriteU32(file, BMP_INFO_HEADER_SIZE) &&
            WriteU32(file, width) &&
            WriteU32(file, height) &&
            WriteU16(file, 1) &&                // Planes
            WriteU16(file, 8) &&                // Bits per pixel
            WriteU32(file, 0) &&                // BI_RGB
            WriteU32(file, imageSize) &&
            WriteU32(file, 0) &&                // X resolution
            WriteU32(file, 0) &&                // Y resolution
            WriteU32(file, BMP_PALETTE_ENTRIES) &&
            WriteU32(file, 0);                  // Important colors
    }

    static bool WriteGrayscalePalette(FILE* file) {
        for(u32 i = 0; i < BMP_PALETTE_ENTRIES; ++i) {

            const u8 intensity = static_cast<u8>(i);

            const u8 entry[4] = {
                intensity,  // Blue
                intensity,  // Green
                intensity,  // Red
                0           // Reserved
            };

            if(std::fwrite(entry, 1, 4, file) != 4)
                return false;
        }

        return true;
    }

    static bool WritePixelData(FILE* file, const FontGlyphBitmap& bitmap, u32 rowStride) {
        const u32 paddingSize = rowStride - bitmap.width;

        const u8 padding[3] = { 0, 0, 0 };

        for(u32 y = bitmap.height; y > 0; --y) {

            const u64 rowIndex = static_cast<u64>(y - 1) * bitmap.width;
            const u8* row = bitmap.pixels.data() + rowIndex;

            if(std::fwrite(row, 1, bitmap.width, file) != bitmap.width) {
                return false;
            }

            if(paddingSize != 0) {

                if(std::fwrite(padding, 1, paddingSize, file) != paddingSize) {
                    return false;
                }
            }
        }

        return true;
    }

    bool FontBitmap_WriteBMP(const char* path, const FontGlyphBitmap& bitmap) {
        if(!path || path[0] == '\0')
            return false;

        if(bitmap.width == 0 || bitmap.height == 0)
            return false;

        // BMP dimensions are signed 32-bit integers.
        if(bitmap.width > 0x7FFFFFFFu || bitmap.height > 0x7FFFFFFFu) {
            return false;
        }

        const u64 pixelCount = static_cast<u64>(bitmap.width) * bitmap.height;

        if(bitmap.pixels.size() != pixelCount)
            return false;

        const u64 rowStride = (static_cast<u64>(bitmap.width) + 3ull) & ~3ull;

        const u64 imageSize = rowStride * bitmap.height;

        const u64 fileSize = BMP_PIXEL_OFFSET + imageSize;

        // BMP file size fields are unsigned 32-bit integers.
        if(imageSize > 0xFFFFFFFFull || fileSize > 0xFFFFFFFFull) {
            return false;
        }

        FILE* file = nullptr;

        if(fopen_s(&file, path, "wb") != 0 || !file)
            return false;

        const bool success = WriteFileHeader(file, static_cast<u32>(fileSize)) &&
            WriteInfoHeader(file, bitmap.width, bitmap.height, static_cast<u32>(imageSize)) &&
            WriteGrayscalePalette(file) &&
            WritePixelData(file, bitmap, static_cast<u32>(rowStride));

        const bool closedSuccessfully = std::fclose(file) == 0;

        return success && closedSuccessfully;
    }

}