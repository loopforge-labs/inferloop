// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

inline std::int32_t runtime::HierarchicalTimerWheel::setTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay) noexcept
{
    return setTimer(timerHandler, initialDelay, 0);
}

inline std::int32_t runtime::HierarchicalTimerWheel::setMsTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay) noexcept
{
    return setMsTimer(timerHandler, initialDelay, 0);
}

inline void runtime::HierarchicalTimerWheel::CancelTimer(TimerHandler* timerHandler) noexcept
{
    RUNTIME_CORE_ASSERT(timerHandler);

    timerHandler->CancelTimer();
}

inline void runtime::HierarchicalTimerWheel::UseMsTimer() noexcept
{
    m_useMsTimer = true;
}

inline bool runtime::HierarchicalTimerWheel::isUseMsTimer() const noexcept
{
    return m_useMsTimer;
}

inline bool runtime::HierarchicalTimerWheel::isEmpty() const noexcept
{
    for (std::uint32_t i = 0; i < WHEEL_SLOTS; ++i)
    {
        if (!m_aryTimerSlot[i].isEmpty())
        {
            return false;
        }
    }
    return true;
}

inline std::int32_t runtime::HierarchicalTimerWheel::setMsTimerImpl(TimerHandler* timerHandler, const std::uint32_t delayTicks) noexcept
{
    std::uint32_t slotOffset = 0;
    std::uint32_t cycleNum = 0;
    ComputeSchedulePosition(delayTicks, slotOffset, cycleNum);
    timerHandler->m_cycleNum = cycleNum;
    return m_aryTimerSlot[(m_curSlot + slotOffset) & WHEEL_SLOTS1].setTimer(timerHandler);
}

inline void runtime::HierarchicalTimerWheel::setMsTimerImpl(TimerHandlerNode* timerHandlerWrapper, const std::uint32_t delayTicks) noexcept
{
    std::uint32_t slotOffset = 0;
    std::uint32_t cycleNum = 0;
    ComputeSchedulePosition(delayTicks, slotOffset, cycleNum);
    timerHandlerWrapper->m_timerHandler->m_cycleNum = cycleNum;
    m_aryTimerSlot[(m_curSlot + slotOffset) & WHEEL_SLOTS1].AddTimer(timerHandlerWrapper);
}
