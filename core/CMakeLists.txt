#engine_core makefile
add_library (core STATIC)

target_sources(core
	PRIVATE
    "src/windows/log_win32.cpp"
    "src/windows/clock_win32.cpp"
    "src/windows/error_win32.cpp"
    "src/windows/thread_util_win32.cpp"
    "src/error.cpp"
    "src/memory.cpp"
    "src/arena.cpp"
    "src/heap_allocator.cpp"
    "src/alloc_tracking.cpp"
    "src/pool_allocator.cpp"
    "src/string_view.cpp"
    "src/string.cpp"
    "src/math.cpp"
    "src/utf/utf8.cpp"
    "src/utf/utf16.cpp"
  PUBLIC
    "inc/core/log.h"
    "inc/core/assert.h"
    "inc/core/types.h"
    "inc/core/clock.h"
    "inc/core/error.h"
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
    "inc/core/unicode.h"
    "inc/core/utf/unicode_types.h"
    "inc/core/utf/utf8.h"
    "inc/core/utf/utf16.h"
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
