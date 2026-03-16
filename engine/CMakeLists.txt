# Physics library (static)
add_library(odin_physics STATIC
    src/propagator.cpp
    src/kdtree.cpp
    src/conjunction.cpp
    src/maneuver.cpp
    src/groundstation.cpp
    src/sim_state.cpp
)
target_include_directories(odin_physics PUBLIC include/)
set_property(TARGET odin_physics PROPERTY POSITION_INDEPENDENT_CODE ON)
target_compile_options(odin_physics PRIVATE -O3)
if(OpenMP_CXX_FOUND)
    target_link_libraries(odin_physics PUBLIC OpenMP::OpenMP_CXX)
    target_compile_definitions(odin_physics PUBLIC ODIN_USE_OPENMP)
endif()

# Python bindings
pybind11_add_module(odin_engine bindings/python_bindings.cpp)
target_link_libraries(odin_engine PRIVATE odin_physics)

add_subdirectory(tests)
