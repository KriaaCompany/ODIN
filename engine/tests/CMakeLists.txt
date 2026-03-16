add_executable(odin_tests test_engine.cpp)
target_link_libraries(odin_tests PRIVATE odin_physics)
target_include_directories(odin_tests PRIVATE ${CMAKE_SOURCE_DIR}/engine/include)

# Pass the project-root reports and data directories as absolute paths at compile time
target_compile_definitions(odin_tests PRIVATE
    ODIN_REPORTS_DIR="${CMAKE_SOURCE_DIR}/reports"
    ODIN_DATA_DIR="${CMAKE_SOURCE_DIR}/data"
)

# Create the reports directory before the binary runs
add_custom_command(TARGET odin_tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_SOURCE_DIR}/reports"
)
