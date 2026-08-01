add_library(font_compiler STATIC)

target_sources(font_compiler
    PRIVATE
        "src/font_compiler.cpp"

        "parse/font_endian.h"
        "parse/font_file.h"
        "parse/font_file.cpp"
        "parse/font_parser.h"
        "parse/font_parser.cpp"
        "parse/font_types.h"
        "parse/head_table.h"
        "parse/head_table.cpp"
        "parse/maxp_table.h"
        "parse/maxp_table.cpp"
        "parse/loca_table.h"
        "parse/loca_table.cpp"
        "parse/glyf_table.h"
        "parse/glyf_table.cpp"
        "parse/cmap_table.h"
        "parse/cmap_table.cpp"
        "parse/hhea_table.h"
        "parse/hhea_table.cpp"
        "parse/hmtx_table.h"
        "parse/hmtx_table.cpp"

    PUBLIC
        "inc/font_compiler/font_compiler.h"
)

target_compile_features(font_compiler PUBLIC cxx_std_20)

target_include_directories(font_compiler
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/inc"
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/parse"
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

source_group("Parse" FILES
    "parse/font_endian.h"
    "parse/font_file.h"
    "parse/font_file.cpp"
    "parse/font_parser.h"
    "parse/font_parser.cpp"
    "parse/font_types.h"
    "parse/head_table.h"
    "parse/head_table.cpp"
    "parse/maxp_table.h"
    "parse/maxp_table.cpp"
    "parse/cmap_table.h"
    "parse/cmap_table.cpp"
    "parse/loca_table.h"
    "parse/loca_table.cpp"
    "parse/glyf_table.h"
    "parse/glyf_table.cpp"
    "parse/hhea_table.h"
    "parse/hhea_table.cpp"
    "parse/hmtx_table.h"
    "parse/hmtx_table.cpp"
)
