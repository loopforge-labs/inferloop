# Connection module

add_subdirectory(acceptor)
add_subdirectory(connector)

target_sources(runtime_core
    PRIVATE FILE_SET connection_headers
    TYPE HEADERS
    BASE_DIRS "${PROJECT_CMAKE_DIR}/src"
    FILES
        ${CMAKE_CURRENT_LIST_DIR}/detail_protocol.h
)
