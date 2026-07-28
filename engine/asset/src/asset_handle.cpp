#include <engine_asset/asset_handle.h>

#include <core/assert.h>

// Minimal xxHash64 implementation (single-file, no STL).
// This is a compact implementation of the xxHash64 algorithm.
// Note: This is not cryptographic; it's for fast hashing / IDs.

namespace ENGINE {

    static inline u64 Rotl64(u64 x, int r) {
        return (x << r) | (x >> (64 - r));
    }

    static inline u64 ReadU64(const void* p) {
        u64 v;
        // unaligned load safe on x86/x64; for strict platforms use memcpy
        const u8* b = (const u8*)p;
        v = (u64)b[0]
            | ((u64)b[1] << 8)
            | ((u64)b[2] << 16)
            | ((u64)b[3] << 24)
            | ((u64)b[4] << 32)
            | ((u64)b[5] << 40)
            | ((u64)b[6] << 48)
            | ((u64)b[7] << 56);
        return v;
    }

    static inline u32 ReadU32(const void* p) {
        u32 v;
        const u8* b = (const u8*)p;
        v = (u32)b[0]
            | ((u32)b[1] << 8)
            | ((u32)b[2] << 16)
            | ((u32)b[3] << 24);
        return v;
    }

    static inline u64 XXH64_Round(u64 acc, u64 input) {
        // PRIME64_2, PRIME64_1
        acc += input * 14029467366897019727ULL;
        acc = Rotl64(acc, 31);
        acc *= 11400714785074694791ULL;
        return acc;
    }

    static inline u64 XXH64_MergeRound(u64 acc, u64 val) {
        acc ^= XXH64_Round(0, val);
        acc *= 11400714785074694791ULL;
        acc += 9650029242287828579ULL;
        return acc;
    }

    AssetId AssetId_FromString(Container::StringView s, u64 seed) {
        const u8* p = (const u8*)s.data;
        const u8* const bEnd = p + s.size;

        // Primes
        constexpr u64 PRIME64_1 = 11400714785074694791ULL;
        constexpr u64 PRIME64_2 = 14029467366897019727ULL;
        constexpr u64 PRIME64_3 = 1609587929392839161ULL;
        constexpr u64 PRIME64_4 = 9650029242287828579ULL;
        constexpr u64 PRIME64_5 = 2870177450012600261ULL;

        u64 h64;

        if(s.size >= 32) {
            const u8* const limit = bEnd - 32;

            u64 v1 = seed + PRIME64_1 + PRIME64_2;
            u64 v2 = seed + PRIME64_2;
            u64 v3 = seed + 0;
            u64 v4 = seed - PRIME64_1;

            do {
                v1 = XXH64_Round(v1, ReadU64(p)); p += 8;
                v2 = XXH64_Round(v2, ReadU64(p)); p += 8;
                v3 = XXH64_Round(v3, ReadU64(p)); p += 8;
                v4 = XXH64_Round(v4, ReadU64(p)); p += 8;
            }
            while(p <= limit);

            h64 = Rotl64(v1, 1) + Rotl64(v2, 7) + Rotl64(v3, 12) + Rotl64(v4, 18);
            h64 = XXH64_MergeRound(h64, v1);
            h64 = XXH64_MergeRound(h64, v2);
            h64 = XXH64_MergeRound(h64, v3);
            h64 = XXH64_MergeRound(h64, v4);
        }
        else {
            h64 = seed + PRIME64_5;
        }

        h64 += (u64)s.size;

        // remaining 8-byte chunks
        while(p + 8 <= bEnd) {
            u64 k1 = XXH64_Round(0, ReadU64(p));
            h64 ^= k1;
            h64 = Rotl64(h64, 27) * PRIME64_1 + PRIME64_4;
            p += 8;
        }

        // remaining 4-byte chunk
        if(p + 4 <= bEnd) {
            h64 ^= (u64)ReadU32(p) * PRIME64_1;
            h64 = Rotl64(h64, 23) * PRIME64_2 + PRIME64_3;
            p += 4;
        }

        // remaining bytes
        while(p < bEnd) {
            h64 ^= (u64)(*p) * PRIME64_5;
            h64 = Rotl64(h64, 11) * PRIME64_1;
            ++p;
        }

        // avalanche
        h64 ^= h64 >> 33;
        h64 *= PRIME64_2;
        h64 ^= h64 >> 29;
        h64 *= PRIME64_3;
        h64 ^= h64 >> 32;

        return h64;
    }

}