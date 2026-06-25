# Reactor module (rewritten with FILE_SET, preserving original conditional logic)
target_sources(runtime_core
    PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/event_fd_notifier.cpp
        ${CMAKE_CURRENT_LIST_DIR}/reactor_handler.cpp
        ${CMAKE_CURRENT_LIST_DIR}/epoll_reactor.cpp

    PRIVATE FILE_SET reactor_headers
    TYPE HEADERS
    BASE_DIRS "${PROJECT_CMAKE_DIR}/src"
    FILES
        ${CMAKE_CURRENT_LIST_DIR}/message_reactor.h
        ${CMAKE_CURRENT_LIST_DIR}/service_reactor.h
        ${CMAKE_CURRENT_LIST_DIR}/timer_reactor.h
        ${CMAKE_CURRENT_LIST_DIR}/timer_reactor.inl
        ${CMAKE_CURRENT_LIST_DIR}/reactor_handler.h
        ${CMAKE_CURRENT_LIST_DIR}/message_reactor.inl
        ${CMAKE_CURRENT_LIST_DIR}/socket_reactor_handler.h
        ${CMAKE_CURRENT_LIST_DIR}/socket_reactor_handler.inl
        ${CMAKE_CURRENT_LIST_DIR}/event_fd_notifier.h
        ${CMAKE_CURRENT_LIST_DIR}/linux_timer_reactor_handler.h
        ${CMAKE_CURRENT_LIST_DIR}/linux_timer_reactor_handler.inl
        ${CMAKE_CURRENT_LIST_DIR}/epoll_reactor.h
        ${CMAKE_CURRENT_LIST_DIR}/epoll_reactor.inl
)
