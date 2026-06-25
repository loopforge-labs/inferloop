target_sources(runtime_core
    PRIVATE FILE_SET reactor_headers
    TYPE HEADERS
    BASE_DIRS "${PROJECT_CMAKE_DIR}/src"
    FILES
        ${CMAKE_CURRENT_LIST_DIR}/socket_connector_base.h
        ${CMAKE_CURRENT_LIST_DIR}/socket_connector_base.inl
        ${CMAKE_CURRENT_LIST_DIR}/socket_tcp_connector.h
        ${CMAKE_CURRENT_LIST_DIR}/socket_tcp_connector.inl

    PRIVATE FILE_SET reactor_headers
    TYPE HEADERS
    BASE_DIRS "${PROJECT_CMAKE_DIR}/src"
    FILES
        ${CMAKE_CURRENT_LIST_DIR}/protocol_connector_base.h
        ${CMAKE_CURRENT_LIST_DIR}/protocol_connector_impl.h
)
