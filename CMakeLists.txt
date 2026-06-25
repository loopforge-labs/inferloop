# ============================================================================
# Top-level Build Configuration
# ============================================================================
cmake_minimum_required(VERSION 3.25)
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()

project(inferloop
    VERSION 1.0.0
    DESCRIPTION "InferLoop unified C++ LLM serving framework"
    LANGUAGES C CXX
)

set(PROJECT_CMAKE_DIR "${CMAKE_CURRENT_LIST_DIR}" CACHE PATH "Project root directory" FORCE)

# ============================================================================
# Global Configuration
# ============================================================================
include("${PROJECT_CMAKE_DIR}/cmake/setup_global_options.cmake")
project_setup_global_options()

# ============================================================================
# Subdirectories
# ============================================================================
if(ENABLE_GOOGLE_TEST)
    include(CTest)
endif()
add_subdirectory(src)
if(ENABLE_GOOGLE_TEST)
    add_subdirectory(src/tests)
endif()

# ============================================================================
# CPack Packaging Configuration
# ============================================================================
# Package metadata
set(CPACK_PACKAGE_NAME "${CMAKE_PROJECT_NAME}")
set(CPACK_PACKAGE_VENDOR "InferLoopLabs")
set(CPACK_PACKAGE_CONTACT "GitHub Issues/Discussions")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_VERSION_MAJOR "${PROJECT_VERSION_MAJOR}")
set(CPACK_PACKAGE_VERSION_MINOR "${PROJECT_VERSION_MINOR}")
set(CPACK_PACKAGE_VERSION_PATCH "${PROJECT_VERSION_PATCH}")

# Platform-specific generators
if(WIN32)
    set(CPACK_GENERATOR "NSIS" CACHE STRING "Default CPack generator" FORCE)
    set(CPACK_NSIS_DISPLAY_NAME "${CMAKE_PROJECT_NAME}")
else()
    # UNIX, Android, and other platforms use TGZ
    set(CPACK_GENERATOR "TGZ" CACHE STRING "Default CPack generator" FORCE)
endif()

# Debian-specific configuration
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "InferLoopLabs")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)

# Output directory
set(CPACK_OUTPUT_FILE_PREFIX "${CMAKE_BINARY_DIR}/package")

# System runtimes (Windows: MSVC redistributables, etc.)
include(InstallRequiredSystemLibraries OPTIONAL)

# Generate CPackConfig.cmake
include(CPack)
