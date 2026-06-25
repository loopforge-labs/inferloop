// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

/**
 * @file os_def.h
 * @brief Operating system definitions for the Linux runtime
 *
 * @details Provides the Linux-facing type aliases and macros used by the
 * OS wrappers for paths, handles, and thread primitives.
 */
#pragma once

#include <alloca.h>
#include <pthread.h>
#include <sys/types.h>

/**
 * @def RUNTIME_CORE_FILE_PATH_SPLIT_CHAR
 * @brief File path separator character used by the retained Linux runtime
 */
#define RUNTIME_CORE_FILE_PATH_SPLIT_CHAR '/'

/**
 * @def RUNTIME_CORE_INVALID_HANDLE
 * @brief Invalid file/socket handle sentinel
 */
#define RUNTIME_CORE_INVALID_HANDLE -1

/**
 * @def RUNTIME_CORE_INVALID_DIR
 * @brief Invalid directory handle sentinel
 */
#define RUNTIME_CORE_INVALID_DIR nullptr

/**
 * @def RUNTIME_CORE_OS_INLINE
 * @brief Inline wrapper marker for Linux-only OS helpers
 */
#define RUNTIME_CORE_OS_INLINE

/**
 * @def runtime_alloca
 * @brief Stack allocation helper
 * @warning Stack allocation may overflow for large buffers; keep usage small.
 */
#define runtime_alloca alloca

/**
 * @namespace runtime::socket
 * @brief Linux runtime OS abstraction namespace
 */
namespace runtime::socket
{
    /**
     * @typedef handle_type
     * @brief Generic handle type for files, pipes, and other OS objects
     */
    using handle_type = int;

    /**
     * @typedef socket_type
     * @brief Socket handle type
     */
    using socket_type = int;

    /**
     * @typedef s_size_t
     * @brief Signed size type for I/O operations (return value of read/write)
     */
    using s_size_t = ssize_t;

    /**
     * @typedef pos_t
     * @brief File position/offset type
     * @note 32-bit: off64_t (for large file support), 64-bit: off_t
     */
#ifdef TARGET_32BIT
    using pos_t = off64_t;
#else
    using pos_t = off_t;
#endif // TARGET_32BIT

    /**
     * @typedef thread_handle_t
     * @brief Thread handle type for pthread-based thread management
     * @see INVALID_THREAD_HANDLE for invalid handle sentinel
     */
    using thread_handle_t = pthread_t;
} // namespace runtime::socket

/**
 * @def INVALID_THREAD_HANDLE
 * @brief Invalid pthread handle sentinel
 */
#define INVALID_THREAD_HANDLE static_cast<runtime::socket::thread_handle_t>(-1)
