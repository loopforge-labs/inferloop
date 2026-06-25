target_sources(runtime_core
    PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/byte_order.cpp
        ${CMAKE_CURRENT_LIST_DIR}/math_utils.cpp
        ${CMAKE_CURRENT_LIST_DIR}/string_utils.cpp

    PRIVATE FILE_SET utils_headers
    TYPE HEADERS
    BASE_DIRS "${PROJECT_CMAKE_DIR}/src"
    FILES
        ${CMAKE_CURRENT_LIST_DIR}/bit_utils.h
        ${CMAKE_CURRENT_LIST_DIR}/bit_utils.inl
        ${CMAKE_CURRENT_LIST_DIR}/byte_order.h
        ${CMAKE_CURRENT_LIST_DIR}/byte_order.inl
        ${CMAKE_CURRENT_LIST_DIR}/math_utils.h
        ${CMAKE_CURRENT_LIST_DIR}/math_utils.inl
        ${CMAKE_CURRENT_LIST_DIR}/string_utils.h
        ${CMAKE_CURRENT_LIST_DIR}/string_utils.inl
)
