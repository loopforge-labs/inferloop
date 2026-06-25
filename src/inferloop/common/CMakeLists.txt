add_library(inferloop_comm INTERFACE)

target_include_directories(inferloop_comm INTERFACE
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_SOURCE_DIR}/src/inferloop)
