target_sources(test_inferloop
    PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/test_ifl_infer_scheduler.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_ifl_server_service.cpp
)

add_subdirectory(engine)
