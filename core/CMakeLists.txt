#engine_core makefile
add_library (core STATIC)

target_sources(core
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
    "inc/core/log.h"
    "inc/core/assert.h"
    "inc/core/types.h"
    "inc/core/clock.h"
    "inc/core/error.h"
    "inc/core/config.h"
    "inc/core/memory.h"
    "inc/core/arena.h"
    "inc/core/array.h"
    "inc/core/heap_allocator.h"
    "inc/core/alloc_tracking.h"
    "inc/core/pool_allocator.h"
    "inc/core/fixed_array.h"
    "inc/core/span.h"
    "inc/core/string_view.h"
    "inc/core/string.h"
    "inc/core/hash_map.h"
    "inc/core/bit_util.h" 
    "inc/core/thread_util.h"
    "inc/core/math_types.h"
    "inc/core/math.h"
    "inc/core/math_simd.h"
    "inc/core/algorithm.h"
)

target_include_directories(core
	PUBLIC
		${CMAKE_CURRENT_SOURCE_DIR}/inc
)

# Windows goodies for your WinMain / Windows.h usage across the project
target_compile_definitions(core
  PUBLIC
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
)

if(MSVC)
  target_compile_options(core PRIVATE /W4 /permissive- /Zc:preprocessor)
else()
  target_compile_options(core PRIVATE -Wall -Wextra -Wpedantic)
endif()

set_target_properties(core PROPERTIES FOLDER "core")
