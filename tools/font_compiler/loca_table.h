#ifndef FONT_COMPILER_LOCA_TABLE_H_
#define FONT_COMPILER_LOCA_TABLE_H_

#include <core/array.h>
#include <core/types.h>

#include "font_types.h"

namespace WM {

	struct FontLocaTable {
		Core::Array<uint32_t> offsets;
	};

	bool FontLocalTable_Parse();
}

#endif