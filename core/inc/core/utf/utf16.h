#ifndef UTF16_H_
#define UTF16_H_

#include <cstdint>
#include <core/utf/unicode_types.h>

namespace UTF {

	size_t UTF16ToCodepoint(const uint16_t* inUTF8, size_t inWordCount, uint32_t* outCodePoints, size_t outCapacity, uint32_t& errorFlags);

    size_t CodepointToUTF16(const uint32_t* inCodePoints, size_t inCount, uint16_t* outUTF16, size_t outCapacity, uint32_t& errorFlags);

}

#endif