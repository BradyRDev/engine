
set(FONT_COMPILER_PARSE_SOURCES
    "src/font_parser.cpp"
    "src/font_file.cpp"
    "src/parse_dump.cpp"
)

set(FONT_COMPILER_PARSE_TABLE_SOURCES
    "table/src/head_table.cpp"
    "table/src/maxp_table.cpp"
    "table/src/cmap_table.cpp"
    "table/src/hhea_table.cpp"
    "table/src/hmtx_table.cpp"
    "table/src/vhea_table.cpp"
    "table/src/vmtx_table.cpp"
    "table/src/loca_table.cpp"
    "table/src/glyf_table.cpp"
    "table/src/os2_table.cpp"
    "table/src/gdef_table.cpp"
    "table/src/class_def_table.cpp"
    "table/src/coverage_table.cpp"
    "table/src/item_variation_store.cpp"
    "table/src/device_table.cpp"
    "table/src/gsub_table.cpp"
    "table/src/script_list_table.cpp"
    "table/src/feature_list_table.cpp"
    "table/src/lookup_list_table.cpp"
    "table/src/sequence_context_table.cpp"
)

set(FONT_COMPILER_PARSE_HEADERS
    "inc/font_endian.h"
    "inc/font_file.h"
    "inc/font_parser.h"
    "inc/font_types.h"
    "inc/parse_dump.h"
)

set(FONT_COMPILER_PARSE_TABLE_HEADERS
    "table/inc/head_table.h"
    "table/inc/maxp_table.h"
    "table/inc/cmap_table.h"
    "table/inc/hhea_table.h"
    "table/inc/hmtx_table.h"
    "table/inc/vhea_table.h"
    "table/inc/vmtx_table.h"
    "table/inc/loca_table.h"
    "table/inc/glyf_table.h"
    "table/inc/os2_table.h"
    "table/inc/gdef_table.h"
    "table/inc/class_def_table.h"
    "table/inc/coverage_table.h"
    "table/inc/item_variation_store.h"
    "table/inc/device_table.h"
    "table/inc/gsub_table.h"
    "table/inc/script_list_table.h"
    "table/inc/feature_list_table.h"
    "table/inc/lookup_list_table.h"
    "table/inc/sequence_context_table.h"
)

target_sources(font_compiler
    PRIVATE
        ${FONT_COMPILER_PARSE_SOURCES}
        ${FONT_COMPILER_PARSE_HEADERS}

        ${FONT_COMPILER_PARSE_TABLE_SOURCES}
        ${FONT_COMPILER_PARSE_TABLE_HEADERS}
)

target_include_directories(font_compiler
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/inc"
        "${CMAKE_CURRENT_SOURCE_DIR}/table/inc"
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
