# ============================================================================
# Runtime Core Build
# ============================================================================
include("${PROJECT_CMAKE_DIR}/cmake/link_feature_dependencies.cmake")

# ============================================================================
# Target Definition
# ============================================================================
add_library(runtime_core SHARED)
add_library(runtime_core::runtime_core ALIAS runtime_core)

project_configure_shared(runtime_core)

# Symbol export macro for all compilers.
set_target_properties(runtime_core PROPERTIES
    DEFINE_SYMBOL "DECLARE_RUNTIME_CORE_EXPORT"
    FOLDER "runtime_core_lib"
)

# ----------------------------------------------------------------------------
# TLS model: force Initial-Exec for every thread_local defined inside libruntime_core.so
# ----------------------------------------------------------------------------
# libruntime_core.so is ALWAYS loaded at process startup via DT_NEEDED (never dlopen'd),
# so its TLS block is part of the static TLS region. The default GCC/Clang
# model for shared libraries is General-Dynamic, which pays one
# `__tls_get_addr` PLT call per access; Initial-Exec collapses every access
# to a single `mov %fs:offset,...`.
#
# This covers (among others) `g_messageAllocShard` in message_allocator,
# `tls_rand_seed` in os_file, and
# any thread_local residue LTO-inlined into _Rb_tree::erase / STL clear paths.
#
# PRIVATE: downstream executables and plugins keep their own (usually faster)
# default TLS model and are not forced into IE.
#
# CAUTION: if libruntime_core.so is ever converted to be dlopen'd as a plugin, this
# flag must be removed -- IE requires static TLS allocation at program start.
if(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    target_compile_options(runtime_core PRIVATE -ftls-model=initial-exec)
endif()

# Public include path: enables `#include "runtime_core/..."`.
target_include_directories(runtime_core PUBLIC
    $<BUILD_INTERFACE:${PROJECT_CMAKE_DIR}/src>
)

# ============================================================================
# Source Files
# ============================================================================
target_sources(runtime_core
    PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/app_manager.cpp
        ${CMAKE_CURRENT_LIST_DIR}/event.cpp
        ${CMAKE_CURRENT_LIST_DIR}/encrypt_lib.cpp
        ${CMAKE_CURRENT_LIST_DIR}/get_time.cpp
        ${CMAKE_CURRENT_LIST_DIR}/task_interface.cpp
        ${CMAKE_CURRENT_LIST_DIR}/runtime_log.cpp
        ${CMAKE_CURRENT_LIST_DIR}/log.cpp
        ${CMAKE_CURRENT_LIST_DIR}/msg_type_utils.cpp
        ${CMAKE_CURRENT_LIST_DIR}/message.cpp
        ${CMAKE_CURRENT_LIST_DIR}/message_address.cpp
        ${CMAKE_CURRENT_LIST_DIR}/outbound_message.cpp
        ${CMAKE_CURRENT_LIST_DIR}/sync_msg_register.cpp
        ${CMAKE_CURRENT_LIST_DIR}/system_messages.cpp
        ${CMAKE_CURRENT_LIST_DIR}/task.cpp
        ${CMAKE_CURRENT_LIST_DIR}/thread_manager.cpp
    PRIVATE FILE_SET runtime_core_private_headers TYPE HEADERS
        BASE_DIRS ${PROJECT_CMAKE_DIR}/src/runtime_core
        FILES
            ${PROJECT_CMAKE_DIR}/src/runtime_core/app_manager.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/app_manager.inl
            ${PROJECT_CMAKE_DIR}/src/runtime_core/event.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/get_time.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/get_time.inl
            ${PROJECT_CMAKE_DIR}/src/runtime_core/task_interface.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/task_interface.inl
            ${PROJECT_CMAKE_DIR}/src/runtime_core/runtime_log.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/runtime_log.inl
            ${PROJECT_CMAKE_DIR}/src/runtime_core/log.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/log.inl
            ${PROJECT_CMAKE_DIR}/src/runtime_core/main.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/main.inl
            ${PROJECT_CMAKE_DIR}/src/runtime_core/msg_type_utils.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/message_address.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/message_address.inl
            ${PROJECT_CMAKE_DIR}/src/runtime_core/message_bit_fields.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/message.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/message.inl
            ${PROJECT_CMAKE_DIR}/src/runtime_core/outbound_message.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/outbound_message.inl
            ${PROJECT_CMAKE_DIR}/src/runtime_core/sync_msg_register.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/system_messages.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/task.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/task.inl
            ${PROJECT_CMAKE_DIR}/src/runtime_core/type_id_pair.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/type_id_pair.inl
    PUBLIC FILE_SET runtime_core_public_headers TYPE HEADERS
        BASE_DIRS ${PROJECT_CMAKE_DIR}/src
        FILES
            ${PROJECT_CMAKE_DIR}/src/runtime_core/allocator.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/comm_def.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/export.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/encrypt_lib.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/encrypt_lib.inl
            ${PROJECT_CMAKE_DIR}/src/runtime_core/log.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/project_assert.h
            ${PROJECT_CMAKE_DIR}/src/runtime_core/project_macros.h
)
add_subdirectory(message_encoding)
add_subdirectory(utils)
add_subdirectory(container)
add_subdirectory(configure)
add_subdirectory(dispatcher)
add_subdirectory(msg_channel)
add_subdirectory(mutex)
add_subdirectory(os)
add_subdirectory(socket)
add_subdirectory(protocol)
add_subdirectory(reactor)
add_subdirectory(connection)
add_subdirectory(timer)
add_subdirectory(transmit)
add_subdirectory(codec)

# ============================================================================
# Dependencies
# ============================================================================
if(NOT TARGET fmt::fmt)
    find_package(fmt CONFIG REQUIRED)
endif()
target_link_libraries(runtime_core PUBLIC fmt::fmt)

project_link_feature_dependencies(runtime_core)

if(NOT TARGET ZLIB::ZLIB)
    find_package(ZLIB REQUIRED)
endif()
target_link_libraries(runtime_core PRIVATE ZLIB::ZLIB)

if(NOT TARGET OpenSSL::SSL OR NOT TARGET OpenSSL::Crypto)
    find_package(OpenSSL REQUIRED)
endif()
target_link_libraries(runtime_core PUBLIC OpenSSL::SSL OpenSSL::Crypto)
target_compile_definitions(runtime_core PUBLIC ENABLE_SSL=1)

# Retained runtime system libraries.
if(NOT TARGET Threads::Threads)
    find_package(Threads REQUIRED)
endif()
target_link_libraries(runtime_core PRIVATE Threads::Threads)

# ============================================================================
# Installation
# ============================================================================
# Follow the retained Linux install layout:
#   - RUNTIME: executables → bin/
#   - LIBRARY: shared libraries (.so) → lib/
#   - ARCHIVE: static libraries (.a) → lib/
install(TARGETS runtime_core
    RUNTIME DESTINATION bin
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib
)
