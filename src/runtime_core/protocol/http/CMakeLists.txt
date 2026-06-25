add_subdirectory(handle_stream)

target_sources(runtime_core
    PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/http_base.cpp
        ${CMAKE_CURRENT_LIST_DIR}/http_common.cpp
        ${CMAKE_CURRENT_LIST_DIR}/http_handler_base.cpp
        ${CMAKE_CURRENT_LIST_DIR}/http_sio_handler.cpp
        ${CMAKE_CURRENT_LIST_DIR}/http_synch_acceptor.cpp
        ${CMAKE_CURRENT_LIST_DIR}/https_synch_acceptor.cpp
        ${CMAKE_CURRENT_LIST_DIR}/i_url_proc.cpp
        ${CMAKE_CURRENT_LIST_DIR}/nest_server_http_service.cpp
        ${CMAKE_CURRENT_LIST_DIR}/server_http_dispatcher.cpp
        ${CMAKE_CURRENT_LIST_DIR}/server_http_handler.cpp
        ${CMAKE_CURRENT_LIST_DIR}/server_http_service.cpp
    PRIVATE FILE_SET http_headers
    TYPE HEADERS
    BASE_DIRS "${PROJECT_CMAKE_DIR}/src"
    FILES
        ${CMAKE_CURRENT_LIST_DIR}/http_types.h
        ${CMAKE_CURRENT_LIST_DIR}/http_service_factory.h
        ${CMAKE_CURRENT_LIST_DIR}/http_base.h
        ${CMAKE_CURRENT_LIST_DIR}/http_base.inl
        ${CMAKE_CURRENT_LIST_DIR}/http_common.h
        ${CMAKE_CURRENT_LIST_DIR}/http_common.inl
        ${CMAKE_CURRENT_LIST_DIR}/http_common_def.h
        ${CMAKE_CURRENT_LIST_DIR}/http_handler.h
        ${CMAKE_CURRENT_LIST_DIR}/http_handler_base.h
        ${CMAKE_CURRENT_LIST_DIR}/http_handler_base.inl
        ${CMAKE_CURRENT_LIST_DIR}/http_sio_handler.h
        ${CMAKE_CURRENT_LIST_DIR}/http_synch_acceptor.h
        ${CMAKE_CURRENT_LIST_DIR}/https_synch_acceptor.h
        ${CMAKE_CURRENT_LIST_DIR}/i_url_proc.h
        ${CMAKE_CURRENT_LIST_DIR}/nest_server_http_service.h
        ${CMAKE_CURRENT_LIST_DIR}/nest_server_http_service.inl
        ${CMAKE_CURRENT_LIST_DIR}/server_http_dispatcher.h
        ${CMAKE_CURRENT_LIST_DIR}/server_http_handler.h
        ${CMAKE_CURRENT_LIST_DIR}/server_http_handler.inl
        ${CMAKE_CURRENT_LIST_DIR}/server_http_service.h
)
