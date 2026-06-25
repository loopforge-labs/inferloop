// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

/**
 * @file reactor_utils.h
 * @brief Common utility functions for reactor implementations
 * 
 * This header provides shared validation and conversion logic used by
 * multiple reactor implementations (epoll, poll, kqueue, etc.) to ensure
 * consistency and reduce code duplication.
 */
#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/log.h"
#include "runtime_core/os/os_socket.h"
#include "runtime_core/utils/bit_utils.h"

namespace runtime::ReactorUtils {

/**
 * @brief Validate reactor event mask
 * 
 * Ensures that at least one valid event type (READ/WRITE/ACCEPT/CONNECT) is specified.
 * This prevents invalid masks like kErrorMask (0x04) which would cause reactors to hang.
 * 
 * @param mask Event mask to validate
 * @param fd File descriptor (for logging, -1 if not available)
 * @param handler Handler pointer (for logging, nullptr if not available)
 * @return 0 if valid, -1 if invalid
 * 
 * @note This function is inline for zero-overhead abstraction
 */
inline std::int32_t ValidateEventMask(
    runtime::socket::react_mask_t mask, 
    int fd = -1, 
    const void* handler = nullptr) noexcept
{
    // Check if at least one valid event type is specified
    if (RUNTIME_CORE_UNLIKELY(runtime::isBitDisabled(mask, runtime::socket::kReadMask) &&
        runtime::isBitDisabled(mask, runtime::socket::kWriteMask) &&
        runtime::isBitDisabled(mask, runtime::socket::kAcceptMask) &&
        runtime::isBitDisabled(mask, runtime::socket::kConnectMask)))
    {
        // Log with available context
        if (fd != -1 && handler != nullptr)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Invalid event mask: fd={}, mask=0x{:X}, handler={}. "
                              "Must specify at least one of: READ/WRITE/ACCEPT/CONNECT",
                              fd, mask, handler);
        }
        else if (fd != -1)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Invalid event mask: fd={}, mask=0x{:X}. "
                              "Must specify at least one of: READ/WRITE/ACCEPT/CONNECT",
                              fd, mask);
        }
        else
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Invalid event mask: mask=0x{:X}. "
                              "Must specify at least one of: READ/WRITE/ACCEPT/CONNECT",
                              mask);
        }
        return -1;
    }
    return 0;
}

/**
 * @brief Check if event mask contains only valid event types
 * 
 * @param mask Event mask to check
 * @return true if mask contains only valid events, false otherwise
 */
inline bool isValidEventMask(runtime::socket::react_mask_t mask) noexcept
{
    // Mask is valid if it contains at least one of the standard event types
    return runtime::isBitEnabled(mask, runtime::socket::kReadMask | 
                                    runtime::socket::kWriteMask | 
                                    runtime::socket::kAcceptMask | 
                                    runtime::socket::kConnectMask);
}

} // namespace runtime::ReactorUtils
