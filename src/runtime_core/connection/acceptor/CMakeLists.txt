target_sources(runtime_core
    PRIVATE FILE_SET reactor_headers
    TYPE HEADERS
    BASE_DIRS "${PROJECT_CMAKE_DIR}/src"
    FILES
        ${CMAKE_CURRENT_LIST_DIR}/socket_acceptor_base.h
        ${CMAKE_CURRENT_LIST_DIR}/socket_acceptor_base.inl
        ${CMAKE_CURRENT_LIST_DIR}/socket_tcp_acceptor.h
        ${CMAKE_CURRENT_LIST_DIR}/socket_tcp_acceptor.inl

    PRIVATE FILE_SET reactor_headers
    TYPE HEADERS
    BASE_DIRS "${PROJECT_CMAKE_DIR}/src"
    FILES
        ${CMAKE_CURRENT_LIST_DIR}/protocol_acceptor_base.h
        ${CMAKE_CURRENT_LIST_DIR}/protocol_acceptor_impl.h
)
