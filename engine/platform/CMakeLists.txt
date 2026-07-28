# engine_platform make file
add_library(engine_platform STATIC)

target_sources(engine_platform
  PRIVATE
    "src/windows/platform_win32.cpp"
    "src/windows/debug_console_win32.cpp"
    "src/windows/input_win32.cpp"
    "src/windows/input_xinput.cpp"
  PUBLIC
    "inc/engine_platform/platform.h" 
    "inc/engine_platform/debug_console.h"
    "inc/engine_platform/input.h"
  )

target_include_directories(engine_platform
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/inc
)

target_link_libraries(engine_platform
  PUBLIC
    core
)

if (WIN32)
  target_link_libraries(engine_platform PUBLIC xinput9_1_0)
endif()

target_compile_definitions(engine_platform
  PUBLIC
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
)

if(MSVC)
  target_compile_options(engine_platform PRIVATE /W4 /permissive- /Zc:preprocessor)
else()
  target_compile_options(engine_platform PRIVATE -Wall -Wextra -Wpedantic)
endif()

set_target_properties(engine_platform PROPERTIES FOLDER "engine")