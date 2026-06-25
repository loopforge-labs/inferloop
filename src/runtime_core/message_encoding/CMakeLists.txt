target_sources(runtime_core
    PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/decode_context.cpp

    PRIVATE FILE_SET message_encoding_headers
    TYPE HEADERS
    BASE_DIRS "${PROJECT_CMAKE_DIR}/src"
    FILES
        ${CMAKE_CURRENT_LIST_DIR}/decode_context.h
        ${CMAKE_CURRENT_LIST_DIR}/decode_context.inl
        ${CMAKE_CURRENT_LIST_DIR}/serialization_codec.h
        ${CMAKE_CURRENT_LIST_DIR}/serialization_codec.inl
)
