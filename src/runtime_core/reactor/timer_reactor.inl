// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/configure/configure.h"

#include "runtime_core/log.h"

template <typename BASE_TYPE>
runtime::TimerReactor<BASE_TYPE>::TimerServiceHandler::TimerServiceHandler(TimerReactor<BASE_TYPE>& reactor) noexcept
    : BASE_TYPE::TimerReactorHandler(reactor)
    , m_timerReactor(reactor)
{
}

template <typename BASE_TYPE>
runtime::TimerReactor<BASE_TYPE>::TimerServiceHandler::~TimerServiceHandler() noexcept
{
    // Only unregister/close if NOT already handled (e.g., via OnExit)
    // This prevents "Invalid fd" errors during normal shutdown while ensuring RAII safety
    if (this->getHandle() != RUNTIME_CORE_INVALID_HANDLE)
    {
        this->UnregisterTimerHandler();
        Close();
    }
}

/**
 * @brief Opens and initializes the timer handler
 *
 * This method creates a timer handle with the specified precision if none exists.
 * It's called during reactor initialization to set up the timer subsystem.
 *
 * @param precisionMillis Timer precision in milliseconds (0 for default precision)
 * @return 0 on success, -1 if timer handle creation failed
 * @note Safe to call multiple times - only creates a handle if none exists
 */
template <typename BASE_TYPE>
std::int32_t runtime::TimerReactor<BASE_TYPE>::TimerServiceHandler::Open(const uint32_t precisionMillis) noexcept
{
    if (this->getHandle() == RUNTIME_CORE_INVALID_HANDLE)
    {
        runtime::socket::handle_type h = this->CreateTimerHandle(precisionMillis);

        if (h == RUNTIME_CORE_INVALID_HANDLE)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to create timer handle with precision={} ms", precisionMillis);
            return -1;
        }

        this->setHandle(h);
    }

    return 0;
}

/**
 * @brief Closes and releases the timer handler resources
 *
 * This method safely closes the timer handle if it's valid and
 * resets the internal handle state. It's called during reactor
 * shutdown to clean up timer resources.
 *
 * @note Safe to call multiple times - only closes if handle is valid
 */
template <typename BASE_TYPE>
void runtime::TimerReactor<BASE_TYPE>::TimerServiceHandler::Close() noexcept
{
    runtime::socket::handle_type h = this->getHandle();

    if (h != RUNTIME_CORE_INVALID_HANDLE)
    {
        this->CloseTimerHandle(h);
    }

    this->setHandle(RUNTIME_CORE_INVALID_HANDLE);
}

template <typename BASE_TYPE>
void runtime::TimerReactor<BASE_TYPE>::TimerServiceHandler::OnTimeout() noexcept
{
    m_timerReactor.OnTimeout();
}

template <typename BASE_TYPE>
runtime::TimerReactor<BASE_TYPE>::TimerReactor() noexcept
    : m_timerReactorHandler(*this)
{
}

template <typename BASE_TYPE>
runtime::TimerReactor<BASE_TYPE>::~TimerReactor() noexcept = default;

template <typename BASE_TYPE>
inline std::int32_t runtime::TimerReactor<BASE_TYPE>::setTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay) noexcept
{
    return m_timerManager.setTimer(timerHandler, initialDelay);
}

template <typename BASE_TYPE>
inline std::int32_t runtime::TimerReactor<BASE_TYPE>::setTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay, const std::uint32_t timerInterval) noexcept
{
    return m_timerManager.setTimer(timerHandler, initialDelay, timerInterval);
}

template <typename BASE_TYPE>
inline std::int32_t runtime::TimerReactor<BASE_TYPE>::ResetTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay, const std::uint32_t timerInterval) noexcept
{
    return m_timerManager.ResetTimer(timerHandler, initialDelay, timerInterval);
}

template <typename BASE_TYPE>
inline std::int32_t runtime::TimerReactor<BASE_TYPE>::setMsTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay) noexcept
{
    return m_timerManager.setMsTimer(timerHandler, initialDelay);
}

template <typename BASE_TYPE>
inline std::int32_t runtime::TimerReactor<BASE_TYPE>::setMsTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay, const std::uint32_t timerInterval) noexcept
{
    return m_timerManager.setMsTimer(timerHandler, initialDelay, timerInterval);
}

template <typename BASE_TYPE>
inline std::int32_t runtime::TimerReactor<BASE_TYPE>::ResetMsTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay, const std::uint32_t timerInterval) noexcept
{
    return m_timerManager.ResetMsTimer(timerHandler, initialDelay, timerInterval);
}

template <typename BASE_TYPE>
inline void runtime::TimerReactor<BASE_TYPE>::CancelTimer(TimerHandler* timerHandler) noexcept
{
    (void)m_timerManager.CancelTimer(timerHandler);
}

template <typename BASE_TYPE>
std::int32_t runtime::TimerReactor<BASE_TYPE>::OnInit() noexcept
{
    RUNTIME_CORE_FWD_CALL(m_timerManager.Init());
    RUNTIME_CORE_FWD_CALL(BASE_TYPE::OnInit());

    std::uint32_t precision = 0;
    if (m_timerManager.isUseMsTimer())
    {
        std::int32_t msUnit = static_cast<std::int32_t>(MS_TIER_UNIT);
        // Try reading from sys_param/ms_timer_unit
        // If failed or not found, msUnit keeps its default value (MS_TIER_UNIT)
        (void)runtime::Config::getProfileInteger("sys_param", "ms_timer_unit", msUnit);
        precision = static_cast<std::uint32_t>(msUnit);

        // IMPORTANT:
        // - Reactor tick unit is configured here (timerfd/OS timer period).
        // - TimerManager's setTimer(seconds) -> ticks conversion must use the same runtime unit.
        runtime::setMsTimerUnitMs(precision);
    }

    RUNTIME_CORE_FWD_CALL(m_timerReactorHandler.Open(precision));

    const std::int32_t result = m_timerReactorHandler.RegisterTimerHandler();
    if (result != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to register timer handler, error code: {}", result);
    }

    return result;
}

template <typename BASE_TYPE>
std::int32_t runtime::TimerReactor<BASE_TYPE>::OnExit() noexcept
{
    // Step 1: Unregister timer handler from reactor BEFORE closing
    m_timerReactorHandler.UnregisterTimerHandler();

    // Close the timer handle before base shutdown so teardown order stays well defined.
    m_timerReactorHandler.Close();

    // Step 2: Call base class exit (which may unregister other handlers)
    const std::int32_t ret = BASE_TYPE::OnExit();
    if (ret != 0)
    {
        RUNTIME_CORE_RUN_WARNING_LOG("Base reactor exit returned non-zero code: {}", ret);
    }

    // Step 3: Exit timer manager
    m_timerManager.Exit();
    return ret;
}

template <typename BASE_TYPE>
void runtime::TimerReactor<BASE_TYPE>::UseMsTimer() noexcept
{
    if (RUNTIME_CORE_UNLIKELY(m_timerReactorHandler.getHandle() != RUNTIME_CORE_INVALID_HANDLE && !m_timerManager.isUseMsTimer()))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("UseMsTimer() must be configured before OnInit(); timer precision is already locked");
        return;
    }
    m_timerManager.UseMsTimer();
}

template <typename BASE_TYPE>
inline void runtime::TimerReactor<BASE_TYPE>::OnTimeout() noexcept
{
    m_timerManager.Tick();
}
