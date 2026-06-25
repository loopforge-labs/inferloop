target_sources(test_runtime_core
    PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/test_bit_utils.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_byte_order.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_math_utils.cpp
        ${CMAKE_CURRENT_LIST_DIR}/test_string_utils.cpp
)
