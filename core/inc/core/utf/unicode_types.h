#ifndef UNICODE_TYPES_H_
#define UNICODE_TYPES_H_

#include <cstdint>

namespace UTF {

	enum ConversionError : uint32_t {
		None = 0,
		InvalidSequence = 1u << 0,
		TruncatedSequence = 1u << 1,
		InvalidArgument = 1u << 2,
		OutputFull = 1u << 3
	};

}


#endif