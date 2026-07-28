# engine_runtime makefile
add_library(engine_runtime STATIC)

target_sources(engine_runtime
  PRIVATE
    "src/runtime.cpp"
    "src/entry.cpp"
  PUBLIC
    "inc/engine_runtime/runtime.h"
    "inc/engine_runtime/entry.h"
    "inc/engine_runtime/config.h"
)

target_include_directories(engine_runtime
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/inc
)

target_link_libraries(engine_runtime
  PUBLIC
    core
    engine_asset
    engine_render
)

if(MSVC)
  target_compile_options(engine_runtime PRIVATE /W4 /permissive- /Zc:preprocessor)
else()
  target_compile_options(engine_runtime PRIVATE -Wall -Wextra -Wpedantic)
endif()

set_target_properties(engine_runtime PROPERTIES FOLDER "engine")