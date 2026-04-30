# engine_asset makefile
add_library(engine_render STATIC)

target_sources(engine_render
  PRIVATE
  "src/d3d12/render_d3d12.cpp"
  PUBLIC
  "inc/engine_render/render.h" 
  "inc/engine_render/render_handles.h"
  "inc/engine_render/render_types.h"
  "inc/engine_render/render_formats.h"
  "inc/engine_render/render_math.h"
  "inc/engine_render/render_states.h"
)

target_include_directories(engine_render
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/inc
)

target_link_libraries(engine_render
  PUBLIC
    engine_core
    engine_platform
    engine_job_system
    engine_asset
    d3d12
    dxgi
    d3dcompiler
    dxguid
)

target_compile_features(engine_render PUBLIC cxx_std_20)


if(MSVC)
  target_compile_options(engine_render PRIVATE /W4 /permissive- /Zc:preprocessor)
else()
  target_compile_options(engine_render PRIVATE -Wall -Wextra -Wpedantic)
endif()

set_target_properties(engine_render PROPERTIES FOLDER "engine")