target_sources(runtime_core
    PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/socket_view.cpp
    PRIVATE FILE_SET socket_headers TYPE HEADERS
        BASE_DIRS ${PROJECT_CMAKE_DIR}/src/runtime_core/socket
        FILES
            ${PROJECT_CMAKE_DIR}/src/runtime_core/socket/socket_common.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/socket/socket_view.h
)
