add_library(font_compiler STATIC)

set(FONT_COMPILER_PARSE_SOURCES
    "parse/src/font_parser.cpp"
    "parse/src/font_file.cpp"
)

set(FONT_COMPILER_PARSE_TABLE_SOURCES
    "parse/table/src/head_table.cpp"
    "parse/table/src/maxp_table.cpp"
    "parse/table/src/cmap_table.cpp"
    "parse/table/src/hhea_table.cpp"
    "parse/table/src/hmtx_table.cpp"
    "parse/table/src/vhea_table.cpp"
    "parse/table/src/vmtx_table.cpp"
    "parse/table/src/loca_table.cpp"
    "parse/table/src/glyf_table.cpp"
)

set(FONT_COMPILER_PARSE_HEADERS
    "parse/inc/font_endian.h"
    "parse/inc/font_file.h"
    "parse/inc/font_parser.h"
    "parse/inc/font_types.h"
)

set(FONT_COMPILER_PARSE_TABLE_HEADERS
    "parse/table/inc/head_table.h"
    "parse/table/inc/maxp_table.h"
    "parse/table/inc/cmap_table.h"
    "parse/table/inc/hhea_table.h"
    "parse/table/inc/hmtx_table.h"
    "parse/table/inc/vhea_table.h"
    "parse/table/inc/vmtx_table.h"
    "parse/table/inc/loca_table.h"
    "parse/table/inc/glyf_table.h"
)

target_sources(font_compiler
    PRIVATE
        "src/font_compiler.cpp"

        ${FONT_COMPILER_PARSE_SOURCES}
        ${FONT_COMPILER_PARSE_HEADERS}

        ${FONT_COMPILER_PARSE_TABLE_SOURCES}
        ${FONT_COMPILER_PARSE_TABLE_HEADERS}

    PUBLIC
        "inc/font_compiler/font_compiler.h"
)

target_compile_features(font_compiler PUBLIC cxx_std_20)

target_include_directories(font_compiler
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/inc"

    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/parse/inc"
        "${CMAKE_CURRENT_SOURCE_DIR}/parse/table/inc"
)

target_link_libraries(font_compiler
    PUBLIC
        tool_core
)

source_group("Public" FILES
    "inc/font_compiler/font_compiler.h"
)

source_group("Source" FILES
    "src/font_compiler.cpp"
)

source_group("Parse\\Headers" FILES
    ${FONT_COMPILER_PARSE_HEADERS}
)

source_group("Parse\\Source" FILES
    ${FONT_COMPILER_PARSE_SOURCES}
)

source_group("Parse\\Table\\Headers" FILES
    ${FONT_COMPILER_PARSE_TABLE_HEADERS}
)

source_group("Parse\\Table\\Source" FILES
    ${FONT_COMPILER_PARSE_TABLE_SOURCES}
)
