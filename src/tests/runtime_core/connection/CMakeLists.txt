target_sources(test_runtime_core
    PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/test_detail_protocol.cpp
)

add_subdirectory(acceptor)
