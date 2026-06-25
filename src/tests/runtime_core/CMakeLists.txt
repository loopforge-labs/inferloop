add_executable(test_runtime_core)
set_target_properties(test_runtime_core PROPERTIES FOLDER "tests")

target_sources(test_runtime_core
    PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/gtest_main.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_allocator.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_event.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_get_time.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_log.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_main.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_message.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_message_address.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_message_bit_fields.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_msg_type_utils.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_outbound_message.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_project_assert.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_project_macros.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_runtime_log.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_sync_msg_register.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_system_messages.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_task.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_task_interface.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_thread_manager.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_type_id_pair.cpp
    PRIVATE FILE_SET runtime_core_test_headers TYPE HEADERS
        BASE_DIRS ${PROJECT_CMAKE_DIR}/src/tests
        FILES
            ${CMAKE_CURRENT_LIST_DIR}/container/runtime_string_test_common.h
)

add_subdirectory(container)
add_subdirectory(configure)
add_subdirectory(connection)
add_subdirectory(dispatcher)
add_subdirectory(message_encoding)
add_subdirectory(msg_channel)
add_subdirectory(mutex)
add_subdirectory(os)
add_subdirectory(protocol)
add_subdirectory(reactor)
add_subdirectory(timer)
add_subdirectory(transmit)
add_subdirectory(utils)

target_link_libraries(test_runtime_core
    PRIVATE
        runtime_core::runtime_core
        GTest::gtest
        Threads::Threads
)

inferloop_add_test(
    NAME runtime_core.unit
    TARGET test_runtime_core
    LABELS "unit;runtime_core"
)

project_configure_executable(test_runtime_core)

install(TARGETS test_runtime_core
    RUNTIME DESTINATION bin
)
