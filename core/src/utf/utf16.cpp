#include "core/utf/utf16.h"

namespace UTF {

    constexpr uint32_t CODEPOINT_MASK = 0x1FFFFF;
    constexpr uint32_t LENGTH_SHIFT = 21;
    constexpr uint32_t STATUS_SHIFT = 24;
    constexpr uint32_t LENGTH_MASK = 0x7;

    constexpr uint32_t STATUS_OK = 0;
    constexpr uint32_t STATUS_INVALID = 1;
    constexpr uint32_t STATUS_TRUNCATED = 2;

	size_t UTF16ToCodepoint(const uint16_t* inUTF16, size_t inWordCount, uint32_t* outCodePoints, size_t outCapacity, uint32_t& errorFlags) {
        errorFlags = ConversionError::None;

        if((!inUTF16 && inWordCount) || (!outCodePoints && outCapacity)) {
            errorFlags = ConversionError::InvalidArgument;
            return 0;
        }

        size_t offset = 0;
        size_t written = 0;

        while(offset < inWordCount) {
            const uint32_t first = inUTF16[offset];

            // Fast path: ordinary BMP code point
            if(first - 0xD800u >= 0x800u) {
                if(written >= outCapacity) {
                    errorFlags |= ConversionError::OutputFull;
                    break;
                }

                outCodePoints[written++] = first;
                ++offset;
                continue;
            }

            // Lone low surrogate
            if(first >= 0xDC00) {
                errorFlags |= ConversionError::InvalidSequence;
                ++offset;
                continue;
            }

            // High surrogate at end of input
            if(inWordCount - offset < 2) {
                errorFlags |= ConversionError::TruncatedSequence;
                break;
            }

            const uint32_t second = inUTF16[offset + 1];

            // High surrogate followed by something other than a low surrogate
            if(second < 0xDC00 || second > 0xDFFF) {
                errorFlags |= ConversionError::InvalidSequence;
                ++offset;
                continue;
            }

            // Valid surrogate pair
            if(written >= outCapacity) {
                errorFlags |= ConversionError::OutputFull;
                break;
            }

            outCodePoints[written++] = 0x10000 + ((first - 0xD800) << 10) + (second - 0xDC00);
            offset += 2;
        }

        return written;
	}

    size_t CodepointToUTF16(const uint32_t* inCodePoints, size_t inCount, uint16_t* outUTF16, size_t outCapacity, uint32_t& errorFlags) {
        errorFlags = ConversionError::None;

        if((!inCodePoints && inCount) || (!outUTF16 && outCapacity)) {
            errorFlags = ConversionError::InvalidArgument;
            return 0;
        }

        size_t written = 0;

        for(size_t i = 0; i < inCount; ++i) {
            const uint32_t cp = inCodePoints[i];

            // Reject invalid Unicode scalar values
            if(cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
                errorFlags |= ConversionError::InvalidSequence;
                continue;
            }

            // Fast path: valid BMP code point
            if(cp <= 0xFFFF) {
                if(written >= outCapacity) {
                    errorFlags |= ConversionError::OutputFull;
                    break;
                }

                outUTF16[written++] = static_cast<uint16_t>(cp);
                continue;
            }

            // Supplementary code point: requires two UTF-16 code units
            if(outCapacity - written < 2) {
                errorFlags |= ConversionError::OutputFull;
                break;
            }

            const uint32_t value = cp - 0x10000;

            outUTF16[written++] = static_cast<uint16_t>(0xD800 | (value >> 10));
            outUTF16[written++] = static_cast<uint16_t>(0xDC00 | (value & 0x3FF));
        }

        return written;
    }

}