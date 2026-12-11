
add_library(font_compiler STATIC)

target_sources(font_compiler
    PRIVATE
        "src/font_compiler.cpp"

    PUBLIC
        "inc/font_compiler/font_compiler.h"
 )

target_compile_features(font_compiler PUBLIC cxx_std_20)

target_include_directories(font_compiler
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/inc"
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

add_subdirectory("parse")
add_subdirectory("build")
