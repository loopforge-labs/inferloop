add_executable(test_inferloop)
set_target_properties(test_inferloop PROPERTIES FOLDER "tests")

target_include_directories(test_inferloop
    PRIVATE
        ${PROJECT_SOURCE_DIR}/src/inferloop
)

target_sources(test_inferloop
    PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/gtest_main.cpp
)

add_subdirectory(server)
add_subdirectory(agent)

target_link_libraries(test_inferloop
    PRIVATE
        ifl_server_test_support
        ifl_agent_test_support
        runtime_core::runtime_core
        GTest::gtest
        Threads::Threads
)

inferloop_add_test(
    NAME inferloop.unit
    TARGET test_inferloop
    LABELS "unit;inferloop"
)

project_configure_executable(test_inferloop)

install(TARGETS test_inferloop
    RUNTIME DESTINATION bin
)
