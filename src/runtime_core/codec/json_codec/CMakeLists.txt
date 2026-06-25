target_sources(runtime_core
    PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/json_api.cpp
        ${CMAKE_CURRENT_LIST_DIR}/json_codec.cpp
    PRIVATE FILE_SET json_codec_headers
    TYPE HEADERS
    BASE_DIRS "${PROJECT_CMAKE_DIR}/src"
    FILES
        ${CMAKE_CURRENT_LIST_DIR}/json_api.h
        ${CMAKE_CURRENT_LIST_DIR}/json_api.inl
        ${CMAKE_CURRENT_LIST_DIR}/json_codec.h
        ${CMAKE_CURRENT_LIST_DIR}/json_codec.inl
        ${CMAKE_CURRENT_LIST_DIR}/json_codec_bind_macros.h
)
