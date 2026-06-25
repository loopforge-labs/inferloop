// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

template <typename TASK>
runtime::TaskTimerHandler<TASK>::TaskTimerHandler(TASK& rTask) noexcept
    : m_rTask(rTask)
{
    // Note: Compile-time interface validation is not feasible here due to:
    // 1. TASK may have overloaded OnTimeout/setTimer methods
    // 2. Methods may be inherited from base classes
    // 3. decltype(&TASK::method) fails with overloaded/inherited functions
    // Interface requirements are documented in the class-level comments.
}

template <typename TASK>
void runtime::TaskTimerHandler<TASK>::OnTimer() noexcept
{
    m_rTask.OnTimeout(this);
}

template <typename TASK>
std::int32_t runtime::TaskTimerHandler<TASK>::setTimer(const std::uint32_t initialDelay) noexcept
{
    return m_rTask.setTimer(this, initialDelay);
}

template <typename TASK>
std::int32_t runtime::TaskTimerHandler<TASK>::setTimer(const std::uint32_t initialDelay, const std::uint32_t timerInterval) noexcept
{
    return m_rTask.setTimer(this, initialDelay, timerInterval);
}