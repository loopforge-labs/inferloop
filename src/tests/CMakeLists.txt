if(NOT BUILD_TESTING OR NOT ENABLE_GOOGLE_TEST)
    return()
endif()

if(NOT TARGET GTest::gtest)
    find_package(GTest CONFIG REQUIRED)
endif()

if(NOT TARGET Threads::Threads)
    find_package(Threads REQUIRED)
endif()

add_subdirectory(runtime_core)
add_subdirectory(inferloop)
