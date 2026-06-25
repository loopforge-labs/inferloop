inferloop_add_app_executable(
    inferloop_agent
    agent
    CONFIG_FILE ${CMAKE_CURRENT_SOURCE_DIR}/ifl_agent.yaml
    SOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/ifl_agent_appmanager.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/ifl_agent_main.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/ifl_agent_service.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/ifl_openai_gateway_service.cpp
    HEADERS
        ${CMAKE_CURRENT_SOURCE_DIR}/ifl_agent_appmanager.h
        ${CMAKE_CURRENT_SOURCE_DIR}/ifl_agent_service.h
        ${CMAKE_CURRENT_SOURCE_DIR}/ifl_openai_gateway_msg.h
        ${CMAKE_CURRENT_SOURCE_DIR}/ifl_openai_gateway_service.h)

inferloop_link_yaml_cpp(inferloop_agent)

# Static support library for unit tests (EXCLUDE_FROM_ALL).
add_library(ifl_agent_test_support STATIC EXCLUDE_FROM_ALL
    ${CMAKE_CURRENT_SOURCE_DIR}/ifl_agent_service.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ifl_openai_gateway_service.cpp)

target_sources(ifl_agent_test_support
    PRIVATE FILE_SET ifl_agent_test_support_headers
    TYPE HEADERS
    BASE_DIRS "${INFERLOOP_ROOT}"
    FILES
        ${CMAKE_CURRENT_SOURCE_DIR}/ifl_agent_service.h
        ${CMAKE_CURRENT_SOURCE_DIR}/ifl_openai_gateway_msg.h
        ${CMAKE_CURRENT_SOURCE_DIR}/ifl_openai_gateway_service.h)

target_include_directories(ifl_agent_test_support PRIVATE
    ${INFERLOOP_ROOT}
    ${INFERLOOP_ROOT}/agent)

target_link_libraries(ifl_agent_test_support PRIVATE runtime_core inferloop_comm)
inferloop_link_yaml_cpp(ifl_agent_test_support)
project_configure_static(ifl_agent_test_support)
