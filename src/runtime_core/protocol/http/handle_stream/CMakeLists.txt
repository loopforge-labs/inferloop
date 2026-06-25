target_sources(runtime_core
    PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/i_handle_stream.cpp
        ${CMAKE_CURRENT_LIST_DIR}/ssl_handle_stream.cpp
        ${CMAKE_CURRENT_LIST_DIR}/tcp_handle_stream.cpp
    PRIVATE FILE_SET http_handle_stream_headers
    TYPE HEADERS
    BASE_DIRS "${PROJECT_CMAKE_DIR}/src"
    FILES
        ${CMAKE_CURRENT_LIST_DIR}/i_handle_stream.h
        ${CMAKE_CURRENT_LIST_DIR}/i_handle_stream.inl
        ${CMAKE_CURRENT_LIST_DIR}/ssl_handle_stream.h
        ${CMAKE_CURRENT_LIST_DIR}/tcp_handle_stream.h
        ${CMAKE_CURRENT_LIST_DIR}/tcp_handle_stream.inl
)
