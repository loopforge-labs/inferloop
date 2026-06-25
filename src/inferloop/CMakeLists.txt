set(INFERLOOP_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
include("${PROJECT_CMAKE_DIR}/cmake/inferloop_targets.cmake")

add_subdirectory(common)
add_subdirectory(server)
add_subdirectory(agent)
