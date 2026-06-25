target_sources(runtime_core
    PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/channel_client_server_service.cpp
        ${CMAKE_CURRENT_LIST_DIR}/channel_client_service.cpp
        ${CMAKE_CURRENT_LIST_DIR}/channel_service.cpp
        ${CMAKE_CURRENT_LIST_DIR}/channel_socket_service.cpp

    PRIVATE FILE_SET channel_headers
    TYPE HEADERS
    BASE_DIRS "${PROJECT_CMAKE_DIR}/src"
    FILES
        ${CMAKE_CURRENT_LIST_DIR}/channel_connector_base.h
        ${CMAKE_CURRENT_LIST_DIR}/channel_connector_impl.h
        ${CMAKE_CURRENT_LIST_DIR}/channel_tcp_connector.h
        ${CMAKE_CURRENT_LIST_DIR}/channel_client_handler.h
        ${CMAKE_CURRENT_LIST_DIR}/channel_client_handler.inl
        ${CMAKE_CURRENT_LIST_DIR}/channel_client_server_service.h
        ${CMAKE_CURRENT_LIST_DIR}/channel_client_service.h
        ${CMAKE_CURRENT_LIST_DIR}/channel_client_service.inl
        ${CMAKE_CURRENT_LIST_DIR}/channel_handler.h
        ${CMAKE_CURRENT_LIST_DIR}/channel_server_handler.h
        ${CMAKE_CURRENT_LIST_DIR}/channel_server_handler.inl
        ${CMAKE_CURRENT_LIST_DIR}/channel_service.h
        ${CMAKE_CURRENT_LIST_DIR}/channel_service.inl

        ${CMAKE_CURRENT_LIST_DIR}/channel_tcp_acceptor.h
        ${CMAKE_CURRENT_LIST_DIR}/channel_socket_handler.h
        ${CMAKE_CURRENT_LIST_DIR}/channel_socket_handler.inl
        ${CMAKE_CURRENT_LIST_DIR}/channel_socket_service.h
        ${CMAKE_CURRENT_LIST_DIR}/channel_socket_service.inl
)
