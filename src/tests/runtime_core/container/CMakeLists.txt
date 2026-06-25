target_sources(test_runtime_core
    PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/test_runtime_string.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_runtime_string_view.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_size_unbound_queue.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_unbound_queue.cpp
)
