#ifndef FONT_ENDIAN_H_
#define FONT_ENDIAN_H_

#include <cstdint>

namespace Font {
    inline uint16_t ReadBigEndian16(const uint8_t* p) {
        return(uint16_t(p[0]) << 8) | uint16_t(p[1]);
    }

    inline uint32_t ReadBigEndian32(const uint8_t* p) {
        return(uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
    }

    inline int16_t ReadSignedBigEndian16(const uint8_t* p) {
        return static_cast<int16_t>(ReadBigEndian16(p));
    }

    inline i32 ReadSignedBigEndian32(const u8* data) {
        return static_cast<i32>(ReadBigEndian32(data));
    }

    inline void WriteBigEndian16(u8* data, u32 offset, u16 value) {
        data[offset + 0] = static_cast<u8>((value >> 8) & 0xFF);
        data[offset + 1] = static_cast<u8>(value & 0xFF);
    }

    inline double Fixed16_16ToDouble(uint32_t value) {
        return static_cast<double>(value) / 65536.0;
    }

    inline f32 ReadF2Dot14(const u8* data) {
        const i16 raw = ReadSignedBigEndian16(data);
        return static_cast<f32>(raw) / 16384.0f;
    }
}

#endif