#ifndef ENGINE_BIT_UTIL_H_
#define ENGINE_BIT_UTIL_H_

#include <engine_core/types.h>

/// @file bit_util.h
/// @ingroup module_engine_core
/// Bit/packing/alignment utility helpers.
namespace ENGINE {

    /// Return true if `x` is a power of two.
    constexpr bool IsPow2(u64 x) { return x && ((x & (x - 1)) == 0); }

    /// Align `value` up to the next multiple of `align` (power of two).
    constexpr u64 AlignUp(u64 value, u64 align) {
        // NOTE: caller must ensure align is pow2
        return (value + (align - 1)) & ~(align - 1);
    }

    /// Align `value` down to the previous multiple of `align` (power of two).
    constexpr u64 AlignDown(u64 value, u64 align) {
        // NOTE: caller must ensure align is pow2
        return value & ~(align - 1);
    }

    /// Return the next power-of-two >= x. Returns 1 when x == 0.
    ///
    /// Commonly used for ring buffers and allocator growth policies.
    constexpr u32 NextPow2(u32 x) {
        if(x <= 1) return 1;
        x--;
        x |= x >> 1;
        x |= x >> 2;
        x |= x >> 4;
        x |= x >> 8;
        x |= x >> 16;
        return x + 1;
    }

    /// Return the next power-of-two >= x. Returns 1 when x == 0.
    constexpr u64 NextPow2(u64 x) {
        if(x <= 1) return 1;
        x--;
        x |= x >> 1;
        x |= x >> 2;
        x |= x >> 4;
        x |= x >> 8;
        x |= x >> 16;
        x |= x >> 32;
        return x + 1;
    }

} // namespace ENGINE

#endif