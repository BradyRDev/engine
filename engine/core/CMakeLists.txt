#engine_core makefile
add_library (engine_core STATIC)

target_sources(engine_core
	PRIVATE
    "src/win32/log_win32.cpp"
    "src/win32/clock_win32.cpp"
    "src/win32/error_win32.cpp"
    "src/win32/thread_util_win32.cpp"
    "src/error.cpp"
    "src/memory.cpp"
    "src/arena.cpp"
    "src/heap_allocator.cpp"
    "src/alloc_tracking.cpp"
    "src/pool_allocator.cpp"
    "src/string_view.cpp"
    "src/string.cpp"
    "src/math.cpp"
  PUBLIC
    "inc/engine_core/log.h"
    "inc/engine_core/assert.h"
    "inc/engine_core/types.h"
    "inc/engine_core/clock.h"
    "inc/engine_core/error.h"
    "inc/engine_core/config.h"
    "inc/engine_core/memory.h"
    "inc/engine_core/arena.h"
    "inc/engine_core/array.h"
    "inc/engine_core/heap_allocator.h"
    "inc/engine_core/alloc_tracking.h"
    "inc/engine_core/pool_allocator.h"
    "inc/engine_core/fixed_array.h"
    "inc/engine_core/span.h"
    "inc/engine_core/string_view.h"
    "inc/engine_core/string.h"
    "inc/engine_core/hash_map.h"
    "inc/engine_core/bit_util.h" 
    "inc/engine_core/thread_util.h"
    "inc/engine_core/math_types.h"
    "inc/engine_core/math.h"
    "inc/engine_core/math_simd.h"
    "inc/engine_core/algorithm.h"
)

target_include_directories(engine_core
	PUBLIC
		${CMAKE_CURRENT_SOURCE_DIR}/inc
)

# Windows goodies for your WinMain / Windows.h usage across the project
target_compile_definitions(engine_core
  PUBLIC
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
)

if(MSVC)
  target_compile_options(engine_core PRIVATE /W4 /permissive- /Zc:preprocessor)
else()
  target_compile_options(engine_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

set_target_properties(engine_core PROPERTIES FOLDER "engine")
