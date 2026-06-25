target_sources(runtime_core
    PRIVATE FILE_SET msg_channel_headers
    TYPE HEADERS
    BASE_DIRS "${PROJECT_CMAKE_DIR}/src"
    FILES
        ${CMAKE_CURRENT_LIST_DIR}/thread_mutex_msg_queue_channel.h
        ${CMAKE_CURRENT_LIST_DIR}/thread_mutex_msg_queue_channel.inl
)
