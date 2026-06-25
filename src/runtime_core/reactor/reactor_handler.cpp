// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/project_assert.h"
#include "runtime_core/log.h"

#include "runtime_core/reactor/reactor_handler.h"

/**
 * @brief Default constructor
 *
 * Initializes a handler with an invalid handle and empty event mask.
 */
runtime::ReactorHandler::ReactorHandler() noexcept
    : m_mask(runtime::socket::kNullMask)
    , m_handle(RUNTIME_CORE_INVALID_HANDLE)
    , m_closeMode(runtime::socket::CloseMode::Immediate)
{
}

/**
 * @brief Constructs a handler with a specific system handle
 *
 * @param handle System handle to be managed by this handler (e.g., socket descriptor)
 * @note The handle is not validated - caller must ensure it is valid
 */
runtime::ReactorHandler::ReactorHandler(const runtime::socket::handle_type handle) noexcept
    : m_mask(runtime::socket::kNullMask)
    , m_handle(handle)
    , m_closeMode(runtime::socket::CloseMode::Immediate)
{
}

runtime::ReactorHandler::ReactorHandler(const runtime::socket::SocketView socket) noexcept
    : ReactorHandler(socket.getHandle())
{
}

/**
 * @brief Virtual destructor for proper polymorphic cleanup
 *
 * CRITICAL REQUIREMENT: Handler MUST be unregistered from reactor before destruction.
 *
 * If the handle is still valid at destruction time, this indicates improper cleanup.
 * In debug builds, an assertion will fire. In release builds, we intentionally DO NOT
 * close the handle to avoid file descriptor reuse race conditions:
 *
 * Race Scenario (if we closed the handle):
 *   1. Handler destructs → closes fd=5
 *   2. System reuses fd=5 for new connection
 *   3. Reactor still monitoring old fd=5 → processes events for wrong connection
 *
 * By NOT closing, we allow the fd to leak (until process termination), which is
 * less severe than the fd reuse race condition. The assertion forces proper cleanup
 * during development.
 *
 * @note Proper cleanup sequence: UnregisterHandler → closeHandle → delete handler
 */
runtime::ReactorHandler::~ReactorHandler() noexcept
{
    const runtime::socket::handle_type handle = m_handle;

    // Assert that handle has been properly invalidated before destruction
    // This helps detect handlers that weren't properly unregistered
    RUNTIME_CORE_ASSERT_MSG(handle == RUNTIME_CORE_INVALID_HANDLE, "Handle not invalidated before destruction");

    // Critical check: if handle is still valid, this is a severe bug
    if (RUNTIME_CORE_UNLIKELY(handle != RUNTIME_CORE_INVALID_HANDLE))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("CRITICAL: Handler destroyed with valid handle {} and mask 0x{:X}. "
                          "Handler must be unregistered from reactor and handle closed before destruction. "
                          "NOT closing handle to avoid fd reuse race - this will leak the file descriptor. "
                          "Fix the code to call UnregisterHandler and closeHandle before destruction.",
                          handle, m_mask);

        // DO NOT close the socket here - let it leak to avoid fd reuse race
        // The fd will be reclaimed when the process terminates
        // This is intentional and safer than causing mysterious bugs with reused fds
        m_handle = RUNTIME_CORE_INVALID_HANDLE;
    }
}

/**
 * @brief Safely closes the managed handle and resets to invalid
 *
 * @return 0 on success, error code on failure
 */
void runtime::ReactorHandler::closeHandle(const runtime::socket::CloseMode mode) noexcept
{
    if (RUNTIME_CORE_LIKELY(m_handle != RUNTIME_CORE_INVALID_HANDLE))
    {
        runtime::socket::CloseSocket(m_handle, mode);
        m_handle = RUNTIME_CORE_INVALID_HANDLE;
    }
    m_closeMode = mode;
}

/**
 * @brief Checks if this handler has a valid system handle
 *
 * @return true if handle is valid, false otherwise
 */
[[nodiscard]] bool runtime::ReactorHandler::hasValidHandle() const noexcept
{
    return m_handle != RUNTIME_CORE_INVALID_HANDLE;
}
