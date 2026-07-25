add_library(wm_tool_core STATIC
    "tool_asset_compiler.h"
    "tool_cmd_line.h"
    "tool_cmd_line.cpp"
)

target_compile_features(wm_tool_core PUBLIC cxx_std_20)

target_link_libraries(wm_tool_core
    PUBLIC
    engine_core
)