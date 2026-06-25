target_sources(test_runtime_core
    PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/test_null_mutex.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_rw_thread_mutex.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_spin_lock.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_thread_mutex.cpp
)
