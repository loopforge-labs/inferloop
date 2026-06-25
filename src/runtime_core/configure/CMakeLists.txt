target_sources(runtime_core
    PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/configure.cpp
        ${CMAKE_CURRENT_LIST_DIR}/yaml_configure.cpp

    PRIVATE FILE_SET configure_headers
    TYPE HEADERS
    BASE_DIRS "${PROJECT_CMAKE_DIR}/src"
    FILES
        ${CMAKE_CURRENT_LIST_DIR}/configure.h
        ${CMAKE_CURRENT_LIST_DIR}/configure.inl
        ${CMAKE_CURRENT_LIST_DIR}/yaml_configure.h
        ${CMAKE_CURRENT_LIST_DIR}/yaml_configure.inl
        ${CMAKE_CURRENT_LIST_DIR}/yaml_decode.h
        ${CMAKE_CURRENT_LIST_DIR}/yaml_decode.inl
        ${CMAKE_CURRENT_LIST_DIR}/yaml_bind_macros.h
)
