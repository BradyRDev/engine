#include "core/utf/utf8.h"


namespace UTF {

    static constexpr uint32_t CODEPOINT_MASK = 0x1FFFFF;
    static constexpr uint32_t LENGTH_SHIFT = 21;
    static constexpr uint32_t STATUS_SHIFT = 24;
    static constexpr uint32_t LENGTH_MASK = 0x7;

    static constexpr uint32_t STATUS_OK = 0;
    static constexpr uint32_t STATUS_INVALID = 1;
    static constexpr uint32_t STATUS_TRUNCATED = 2;

    static uint32_t DecodeUTF8_GreaterThan2Byte(const uint8_t* data, size_t length) {
        // Preconditions:
        // data != nullptr
        // length > 0
        // data[0] >= 0x80

        const uint8_t first = data[0];

        uint32_t codepoint = 0;
        uint32_t expectedLength = 0;

        if(first >= 0xC2 && first <= 0xDF) {
            expectedLength = 2;
            codepoint = first & 0x1F;
        }
        else if(first >= 0xE0 && first <= 0xEF) {
            expectedLength = 3;
            codepoint = first & 0x0F;
        }
        else if(first >= 0xF0 && first <= 0xF4) {
            expectedLength = 4;
            codepoint = first & 0x07;
        }
        else {
            return (STATUS_INVALID << STATUS_SHIFT) |
                (1u << LENGTH_SHIFT);
        }

        for(uint32_t i = 1; i < expectedLength; ++i) {
            if(i >= length) {
                return (STATUS_TRUNCATED << STATUS_SHIFT) | (i << LENGTH_SHIFT);
            }

            const uint8_t byte = data[i];

            if((byte & 0xC0) != 0x80) {
                return (STATUS_INVALID << STATUS_SHIFT) | (i << LENGTH_SHIFT);
            }

            if(i == 1) {
                if((first == 0xE0 && byte < 0xA0) || (first == 0xED && byte > 0x9F) 
                    || (first == 0xF0 && byte < 0x90) || (first == 0xF4 && byte > 0x8F)) {
                    return (STATUS_INVALID << STATUS_SHIFT) | (1u << LENGTH_SHIFT);
                }
            }
            codepoint = (codepoint << 6) | (byte & 0x3F);
        }

        return codepoint | (expectedLength << LENGTH_SHIFT);
    }

    size_t UTF8ToCodepoint(const uint8_t* inUTF8, size_t inByteCount, uint32_t* outCodePoints, size_t outCapacity, uint32_t& errorFlags) {
        errorFlags = ConversionError::None;

        if((inUTF8 == nullptr && inByteCount > 0) || (outCodePoints == nullptr && inByteCount > 0)) {
            errorFlags |= ConversionError::InvalidArgument;
            return 0;
        }

        size_t offset = 0;
        size_t written = 0;

        while(offset < inByteCount) {
            const uint8_t first = inUTF8[offset];

            if(first < 0x80) {
                if(written >= outCapacity) {
                    errorFlags |= ConversionError::OutputFull;
                    break;
                }

                outCodePoints[written++] = first;
                ++offset;
                continue;
            }

            uint32_t result = DecodeUTF8_GreaterThan2Byte(inUTF8 + offset, inByteCount - offset);
            const uint32_t status = result >> STATUS_SHIFT;
            const uint32_t consumed = (result >> LENGTH_SHIFT) & LENGTH_MASK;

            if(status == STATUS_OK) {
                if(written >= outCapacity) {
                    errorFlags |= ConversionError::OutputFull;
                    break;
                }

                outCodePoints[written++] = result & CODEPOINT_MASK;
            }
            else {
                errorFlags |= (status == STATUS_TRUNCATED) ? ConversionError::TruncatedSequence : ConversionError::InvalidSequence;
            }
            offset += consumed;
        }

        return written;
    }

    size_t CodepointToUTF8(const uint32_t* inCodePoints, size_t inCount, uint8_t* outUTF8, size_t outCapacity, uint32_t& errorFlags) {
        errorFlags = ConversionError::None;

        if((!inCodePoints && inCount) || (!outUTF8 && outCapacity)) {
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

            // ASCII fast path
            if(cp < 0x80) {
                if(written >= outCapacity) {
                    errorFlags |= ConversionError::OutputFull;
                    break;
                }

                outUTF8[written++] = static_cast<uint8_t>(cp);
                continue;
            }

            // Determine required byte count
            const size_t required = (cp < 0x800) ? 2 : (cp < 0x10000) ? 3 : 4;

            // Ensure entire sequence fits before writing
            if(required > outCapacity - written) {
                errorFlags |= ConversionError::OutputFull;
                break;
            }

            if(required == 2) {
                outUTF8[written++] = static_cast<uint8_t>(0xC0 | (cp >> 6));
                outUTF8[written++] = static_cast<uint8_t>(0x80 | (cp & 0x3F));
            }
            else if(required == 3) {
                outUTF8[written++] = static_cast<uint8_t>(0xE0 | (cp >> 12));
                outUTF8[written++] = static_cast<uint8_t>(0x80 | ((cp >> 6) & 0x3F));
                outUTF8[written++] = static_cast<uint8_t>(0x80 | (cp & 0x3F));
            }
            else {
                outUTF8[written++] = static_cast<uint8_t>(0xF0 | (cp >> 18));
                outUTF8[written++] = static_cast<uint8_t>(0x80 | ((cp >> 12) & 0x3F));
                outUTF8[written++] = static_cast<uint8_t>(0x80 | ((cp >> 6) & 0x3F));
                outUTF8[written++] = static_cast<uint8_t>(0x80 | (cp & 0x3F));
            }
        }

        return written;
    }

}