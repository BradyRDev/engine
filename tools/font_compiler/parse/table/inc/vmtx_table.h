#ifndef FONT_VMTX_TABLE_H_
#define FONT_VMTX_TABLE_H_

#include <font_file.h>
#include <font_types.h>

namespace Font {

    bool VmtxTable_Parse(const FontFile& file, ParseResult* result);

}

#endif