add_executable(wm_assetc
    "main.cpp"
)

target_compile_features(wm_assetc PRIVATE cxx_std_20)

target_link_libraries(wm_assetc
    PRIVATE
    wm_tool_core
    wm_font_compiler
)

set_target_properties(wm_assetc PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/tools"
)