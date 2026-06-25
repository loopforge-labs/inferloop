target_sources(runtime_core
    PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/runtime_string.cpp

    PRIVATE FILE_SET container_headers
    TYPE HEADERS
    BASE_DIRS "${PROJECT_CMAKE_DIR}/src"
    FILES
        ${CMAKE_CURRENT_LIST_DIR}/runtime_string.h
        ${CMAKE_CURRENT_LIST_DIR}/runtime_string.inl
        ${CMAKE_CURRENT_LIST_DIR}/runtime_string_view.h
        ${CMAKE_CURRENT_LIST_DIR}/runtime_string_view.inl
        ${CMAKE_CURRENT_LIST_DIR}/size_unbound_queue.h
        ${CMAKE_CURRENT_LIST_DIR}/size_unbound_queue.inl
        ${CMAKE_CURRENT_LIST_DIR}/unbound_queue.h
        ${CMAKE_CURRENT_LIST_DIR}/unbound_queue.inl
)
