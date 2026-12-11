#ifndef UTF8_H_
#define UTF8_H_

#include <cstdint>
#include <core/utf/unicode_types.h>

namespace UTF {

	size_t UTF8ToCodepoint(const uint8_t* inUTF8, size_t inByteCount, uint32_t* outCodePoints, size_t outCapacity, uint32_t& errorFlags);

    size_t CodepointToUTF8(const uint32_t* inCodePoints, size_t inCount, uint8_t* outUTF8, size_t outCapacity, uint32_t& errorFlags);

}

#endif