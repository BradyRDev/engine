add_library(tool_core STATIC
    "tool_asset_compiler.h"
    "tool_cmd_line.h"
    "tool_cmd_line.cpp"
)

target_compile_features(tool_core PUBLIC cxx_std_20)

target_include_directories(tool_core
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

target_link_libraries(tool_core
    PUBLIC
        core
)
