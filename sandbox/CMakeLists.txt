# sandbox (game) makefile
add_executable(sandbox WIN32
  "main.cpp"
)

set(SHADER_SOURCE_DIR ${CMAKE_SOURCE_DIR}/assets)
set(SHADER_OUTPUT_DIR $<TARGET_FILE_DIR:sandbox>/assets)

add_custom_command(TARGET sandbox POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${SHADER_OUTPUT_DIR}
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${SHADER_SOURCE_DIR}
        ${SHADER_OUTPUT_DIR}
)

target_link_libraries(sandbox 
	PRIVATE 
	engine_runtime
)

set_target_properties(sandbox PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

if(MSVC)
  target_compile_options(sandbox PRIVATE /W4 /permissive- /Zc:preprocessor)
else()
  target_compile_options(sandbox PRIVATE -Wall -Wextra -Wpedantic)
endif()

set_target_properties(sandbox PROPERTIES FOLDER "sandbox")