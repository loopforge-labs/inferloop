// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/log.h"

#include "runtime_core/event.h"

runtime::RuntimeEvent::RuntimeEvent() noexcept
{
    ::pthread_mutex_init(&m_mutex, nullptr);

    // Initialize condition variable with monotonic clock
    pthread_condattr_t attr;
    ::pthread_condattr_init(&attr);
    ::pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
    ::pthread_cond_init(&m_cond, &attr);
    ::pthread_condattr_destroy(&attr);
}

runtime::RuntimeEvent::~RuntimeEvent() noexcept
{
    ::pthread_cond_destroy(&m_cond);
    ::pthread_mutex_destroy(&m_mutex);
}

/**
 * Wait for event with timeout
 * @note Caller must have acquired the mutex with Acquire() before calling
 * @param sec Maximum time to wait in seconds
 * @return true if signaled or timed out successfully, false only on error
 */
bool runtime::RuntimeEvent::Wait(const time_t sec) noexcept
{
    struct timespec ts;

    // Get current time using monotonic clock (relative time)
    ::clock_gettime(CLOCK_MONOTONIC, &ts);

    // Add the wait duration to current time
    const time_t clampedSec = (sec <= 0) ? 0 : sec;
    ts.tv_sec += clampedSec;

    // Wait with timeout using monotonic clock (unaffected by system time changes)
    const int result = ::pthread_cond_timedwait(&m_cond, &m_mutex, &ts);

    if (result == 0)
    {
        return true; // signaled
    }

    if (result == ETIMEDOUT)
    {
        return false; // timeout - not signaled
    }

    RUNTIME_CORE_RUN_WARNING_LOG("pthread_cond_timedwait failed: {}", strerror(result));
    return false; // error
}

void runtime::RuntimeEvent::WaitIndefinitely() noexcept
{
    ::pthread_cond_wait(&m_cond, &m_mutex);
}

void runtime::RuntimeEvent::Signal() noexcept
{
    ::pthread_cond_signal(&m_cond);
}

void runtime::RuntimeEvent::SignalAll() noexcept
{
    ::pthread_cond_broadcast(&m_cond);
}

void runtime::RuntimeEvent::Acquire() noexcept
{
    ::pthread_mutex_lock(&m_mutex);
}

void runtime::RuntimeEvent::Release() noexcept
{
    ::pthread_mutex_unlock(&m_mutex);
}
