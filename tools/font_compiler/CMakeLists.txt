add_library(wm_font_compiler STATIC
    "font_compiler.h"
    "font_compiler.cpp"
    "font_file.h" 
    "font_file.cpp"
    "font_parser.h"
    "font_parser.cpp" 
    "head_table.h"
    "head_table.cpp"
    "font_types.h"
    "font_endian.h"
    "maxp_table.h" 
    "maxp_table.cpp"
    "loca_table.h"
    "loca_table.cpp"
)

target_compile_features(wm_font_compiler PUBLIC cxx_std_20)

target_link_libraries(wm_font_compiler
    PUBLIC
    wm_tool_core
)