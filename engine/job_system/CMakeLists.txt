# engine_job_system makefile
add_library(engine_job_system STATIC)

target_sources(engine_job_system
  PRIVATE
  "src/win32/jobs_win32.cpp"
  "src/lockfree/vyukov_mpmc_queue.h"
  "src/lockfree/chase_lev_deque.h"
  
  PUBLIC
  "inc/engine_job_system/jobs.h"
  "inc/engine_job_system/job_config.h"
  "inc/engine_job_system/job_types.h"
  )

target_include_directories(engine_job_system
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/inc
)

target_link_libraries(engine_job_system
  PUBLIC
    engine_core
    engine_platform
)

# If your platform layer already links system libs, you might not need this.
# But it's safe for thread naming + semaphore + thread APIs.
if (WIN32)
    target_link_libraries(engine_job_system PUBLIC kernel32)
endif()

target_compile_features(engine_job_system PUBLIC cxx_std_20)


if(MSVC)
  target_compile_options(engine_job_system PRIVATE /W4 /permissive- /Zc:preprocessor)
else()
  target_compile_options(engine_job_system PRIVATE -Wall -Wextra -Wpedantic)
endif()

set_target_properties(engine_job_system PROPERTIES FOLDER "engine")