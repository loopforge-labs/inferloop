target_sources(runtime_core
    PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/timer_handler.cpp
        ${CMAKE_CURRENT_LIST_DIR}/timer_manager.cpp
        ${CMAKE_CURRENT_LIST_DIR}/timer_handler_node.cpp
        ${CMAKE_CURRENT_LIST_DIR}/timer_slot.cpp

    PRIVATE FILE_SET timer_headers
    TYPE HEADERS
    BASE_DIRS "${PROJECT_CMAKE_DIR}/src"
    FILES
        ${CMAKE_CURRENT_LIST_DIR}/timer_comm_def.h
        ${CMAKE_CURRENT_LIST_DIR}/task_timer_handler.h
        ${CMAKE_CURRENT_LIST_DIR}/task_timer_handler.inl
        ${CMAKE_CURRENT_LIST_DIR}/timer_handler.h
        ${CMAKE_CURRENT_LIST_DIR}/timer_handler.inl
        ${CMAKE_CURRENT_LIST_DIR}/timer_manager.h
        ${CMAKE_CURRENT_LIST_DIR}/timer_manager.inl
        ${CMAKE_CURRENT_LIST_DIR}/timer_handler_node.h
        ${CMAKE_CURRENT_LIST_DIR}/timer_slot.h
        ${CMAKE_CURRENT_LIST_DIR}/timer_slot.inl
)
