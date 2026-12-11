#ifndef FONT_PARSER_H_
#define FONT_PARSER_H_

#include <font_file.h>
#include <font_types.h>

#include <head_table.h>
#include <maxp_table.h>
#include <cmap_table.h>
#include <hhea_table.h>
#include <hmtx_table.h>
#include <vhea_table.h>
#include <vmtx_table.h>
#include <loca_table.h>
#include <glyf_table.h>
#include <os2_table.h>
#include <gdef_table.h>
#include <gsub_table.h>

namespace Font {

    enum class FontParseCapability : u32 {
        None = 0,
        GSUB = 1u << 0
    };

    struct FontLayoutData {
        GdefTable gdef = {};
        bool hasGdef = false;

        GsubTable gsub = {};
        bool hasGsub = false;

    };

    struct ParsedFont {
        HeadTable head = {};
        MaxpTable maxp = {};

        CmapTable cmap = {};

        HheaTable hhea = {};
        HmtxTable hmtx = {};

        VheaTable vhea = {};
        VmtxTable vmtx = {};
        bool hasVerticalMetrics = false;

        GlyfTable glyf = {};

        OS2Table os2 = {};

        FontLayoutData layout = {};
    };

    struct ParseResult {
        FontType type = FontType::Unknown;
        OffsetTable offsetTable = {};

        TableRecord tables[kMaxTables] = {};
        u32 tableCount = 0;

        LocaTable loca = {};
        ParsedFont font = {};
    };

    inline const TableRecord* FindTableRecord(const ParseResult& result, u32 tag) {
        for(u32 i = 0; i < result.tableCount; ++i) {
            if(result.tables[i].tag == tag) {
                return &result.tables[i];
            }
        }
        return nullptr;
    }

    bool FontParser_Parse(const FontFile& file, ParseResult* outResult);

    const char* FontType_ToString(FontType type);
}

#endif