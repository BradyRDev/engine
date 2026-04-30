# engine_asset makefile
add_library(engine_asset STATIC)

target_sources(engine_asset
  PRIVATE
  "src/asset_handle.cpp"
  "src/asset_manager.cpp"
  "src/asset_blob.cpp"
  PUBLIC
  "inc/engine_asset/asset_type.h"
  "inc/engine_asset/asset_handle.h"
  "inc/engine_asset/asset_manager.h"
  "inc/engine_asset/asset_blob.h" 
 )

target_include_directories(engine_asset
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/inc
)

target_link_libraries(engine_asset
  PUBLIC
    engine_core
    engine_job_system
)

target_compile_features(engine_asset PUBLIC cxx_std_20)


if(MSVC)
  target_compile_options(engine_asset PRIVATE /W4 /permissive- /Zc:preprocessor)
else()
  target_compile_options(engine_asset PRIVATE -Wall -Wextra -Wpedantic)
endif()

set_target_properties(engine_asset PROPERTIES FOLDER "engine")