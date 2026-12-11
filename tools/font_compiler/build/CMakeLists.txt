target_sources(font_compiler
    PRIVATE
        "src/font_builder.cpp"
        "inc/font_builder.h"
        "inc/font_asset.h"
        "src/font_asset.cpp"
        "inc/font_glyph_selection.h"
        "src/font_glyph_selection.cpp" 
        "inc/font_rasterizer.h" 
        "src/font_rasterizer.cpp"        
        "inc/font_bitmap.h" 
        "src/font_bitmap.cpp"
)

target_include_directories(font_compiler
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/inc"
)

source_group("Build\\Headers" FILES
    "inc/font_builder.h"
    "inc/font_asset.h"
    "inc/font_glyph_selection.h"
    "inc/font_rasterizer.h"
    "inc/font_bitmap.h"
)

source_group("Build\\Source" FILES
    "src/font_builder.cpp"
    "src/font_asset.cpp"
    "src/font_rasterizer.cpp"
    "src/font_bitmap.cpp"
)