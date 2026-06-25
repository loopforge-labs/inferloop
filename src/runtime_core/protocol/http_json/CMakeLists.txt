target_sources(runtime_core
    PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/server_http_json_service.cpp
    PRIVATE FILE_SET http_json_headers
    TYPE HEADERS
    BASE_DIRS "${PROJECT_CMAKE_DIR}/src"
    FILES
        ${CMAKE_CURRENT_LIST_DIR}/server_http_json_service.h
        ${CMAKE_CURRENT_LIST_DIR}/server_http_json_service.inl
)
