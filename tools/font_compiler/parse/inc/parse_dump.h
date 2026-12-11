#ifndef FONT_PARSE_DUMP_H_
#define FONT_PARSE_DUMP_H_

#include "font_parser.h"

#define PARSE_DUMP_NONE        (0u)
#define PARSE_DUMP_SUMMARY     (1u << 0)
#define PARSE_DUMP_TABLES      (1u << 1)
#define PARSE_DUMP_METRICS     (1u << 2)
#define PARSE_DUMP_CMAP        (1u << 3)
#define PARSE_DUMP_GLYPHS      (1u << 4)
#define PARSE_DUMP_GSUB        (1u << 5)
#define PARSE_DUMP_GSUB_RULES  (1u << 6)
#define PARSE_DUMP_GDEF        (1u << 7)


namespace Font {

    using ParseDumpFlags = u16;

    void DumpParseResult(const FontFile& fontFile, const ParseResult& result, ParseDumpFlags flags);

}

#endif