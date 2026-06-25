// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/os/os_last_error.h"
#include "runtime_core/os/os_timer_handle.h"

#include "runtime_core/log.h"

/// @brief Construct timer handler associated with reactor
/// @note Handler is not automatically registered; call RegisterTimerHandler() after setup
template <typename REACTOR>
runtime::LinuxTimerReactorHandler<REACTOR>::LinuxTimerReactorHandler(REACTOR& reactor) noexcept
    : m_reactor(reactor)
{
}

/// @brief Process timerfd read event (timer expired)
///
/// Reads expiration count from timerfd and calls OnTimeout() for each expiration.
/// Includes EINTR recovery and caps maximum expirations to prevent blocking.
template <typename REACTOR>
void runtime::LinuxTimerReactorHandler<REACTOR>::HandleInput() noexcept
{
    const int fd = this->getHandle();
    
    // Early return: invalid handle
    if (RUNTIME_CORE_UNLIKELY(fd < 0))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Invalid timerfd handle: {}", fd);
        return;
    }

    std::uint64_t expirationCount = 0;
    ssize_t bytesRead;

    // Read expiration count with EINTR recovery (timerfd is non-blocking)
    do
    {
        bytesRead = ::read(fd, &expirationCount, sizeof(expirationCount));
    } while (RUNTIME_CORE_UNLIKELY(bytesRead == -1 && errno == EINTR));

    // Early return: read error
    if (RUNTIME_CORE_UNLIKELY(bytesRead == -1))
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Failed to read from timerfd {}: errno={} ({})", 
                          fd, errno, strerror(errno));
        return;
    }

    // Early return: incomplete read
    if (RUNTIME_CORE_UNLIKELY(bytesRead != static_cast<ssize_t>(sizeof(expirationCount))))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Incomplete read from timerfd {}: expected {} bytes, got {}",
                          fd, sizeof(expirationCount), bytesRead);
        return;
    }

    // Early return: spurious event (no expirations)
    if (RUNTIME_CORE_UNLIKELY(expirationCount == 0))
    {
        RUNTIME_CORE_RUN_WARNING_LOG("Spurious timer event - no expirations reported");
        return;
    }

    // Cap excessive expirations to prevent blocking
    static constexpr std::uint64_t MAX_EXPIRATIONS = 1000;
    if (RUNTIME_CORE_UNLIKELY(expirationCount > MAX_EXPIRATIONS))
    {
        RUNTIME_CORE_RUN_WARNING_LOG("Excessive timer expirations: {} (capping at {})", 
                            expirationCount, MAX_EXPIRATIONS);
        expirationCount = MAX_EXPIRATIONS;
    }

    // Normal path: process each expiration
    for (std::uint64_t i = 0; i < expirationCount; ++i)
    {
        this->OnTimeout();
    }
}

/// @brief Handle output event (not used for timerfd)
template <typename REACTOR>
void runtime::LinuxTimerReactorHandler<REACTOR>::HandleOutput() noexcept
{
    // No implementation needed - timerfd only generates read events
}

/// @brief Handle exception event (not used for timerfd)
template <typename REACTOR>
void runtime::LinuxTimerReactorHandler<REACTOR>::HandleException() noexcept
{
    // No implementation needed - errors are handled in HandleInput
}

/// @brief Register this handler with reactor for read events
template <typename REACTOR>
std::int32_t runtime::LinuxTimerReactorHandler<REACTOR>::RegisterTimerHandler() noexcept
{
    return m_reactor.RegisterHandler(this, runtime::socket::kReadMask);
}

/// @brief Unregister this handler from reactor
template <typename REACTOR>
std::int32_t runtime::LinuxTimerReactorHandler<REACTOR>::UnregisterTimerHandler() noexcept
{
    return m_reactor.UnregisterHandler(this, runtime::socket::kAllEventsMask);
}

/// @brief Create timerfd handle with specified precision
template <typename REACTOR>
runtime::socket::handle_type runtime::LinuxTimerReactorHandler<REACTOR>::CreateTimerHandle(const std::uint32_t precisionMillis) noexcept
{
    return runtime::socket::CreateTimerHandle(precisionMillis);
}

/// @brief Close timerfd handle
template <typename REACTOR>
void runtime::LinuxTimerReactorHandler<REACTOR>::CloseTimerHandle(runtime::socket::handle_type h) noexcept
{
    runtime::socket::CloseTimerHandle(h);
}
