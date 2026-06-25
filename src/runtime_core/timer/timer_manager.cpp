// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/allocator.h"
#include "runtime_core/log.h"
#include "runtime_core/timer/timer_manager.h"

runtime::HierarchicalTimerWheel ::HierarchicalTimerWheel() noexcept
    : m_useMsTimer(false)
    , m_curSlot(0)
{
}

runtime::HierarchicalTimerWheel::~HierarchicalTimerWheel() = default;

void runtime::HierarchicalTimerWheel::ComputeSchedulePosition(const std::uint32_t delayTicks,
                                                              std::uint32_t& slotOffset,
                                                              std::uint32_t& cycleNum) const noexcept
{
    RUNTIME_CORE_ASSERT(delayTicks > 0U);

    const bool schedulingDuringExpire = m_aryTimerSlot[m_curSlot].isDuringExpire();
    if (schedulingDuringExpire)
    {
        slotOffset = delayTicks;
        cycleNum = (delayTicks - 1U) >> WHEEL_SHIFT;
    }
    else
    {
        slotOffset = delayTicks - 1U;
        cycleNum = slotOffset >> WHEEL_SHIFT;
    }
}

std::int32_t runtime::HierarchicalTimerWheel::Init() noexcept
{
    for (std::uint32_t i = 0; i < WHEEL_SLOTS; ++i)
    {
        m_aryTimerSlot[i].Init(this);
    }
    return 0;
}

void runtime::HierarchicalTimerWheel::Exit() noexcept
{
    for (std::uint32_t i = 0; i < WHEEL_SLOTS; ++i)
    {
        m_aryTimerSlot[i].Exit();
    }
}

std::int32_t runtime::HierarchicalTimerWheel::setTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay, const std::uint32_t timerInterval) noexcept
{
    if (m_useMsTimer)
    {
        const std::uint64_t delayTicks64 = SecondsToMsTicksCeil(initialDelay);
        const std::uint64_t intervalTicks64 = SecondsToMsTicksCeil(timerInterval);
        if (delayTicks64 > std::numeric_limits<std::uint32_t>::max()
            || intervalTicks64 > std::numeric_limits<std::uint32_t>::max())
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Timer parameters exceed single-layer timer wheel range after ms conversion");
            return -1;
        }
        return setMsTimer(timerHandler,
                          static_cast<std::uint32_t>(delayTicks64),
                          static_cast<std::uint32_t>(intervalTicks64));
    }
    return setMsTimer(timerHandler, initialDelay, timerInterval);
}

std::int32_t runtime::HierarchicalTimerWheel::ResetTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay, const std::uint32_t timerInterval) noexcept
{
    if (timerHandler == nullptr)
    {
        return -1;
    }
    CancelTimer(timerHandler);
    return setTimer(timerHandler, initialDelay, timerInterval);
}

std::int32_t runtime::HierarchicalTimerWheel::setMsTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay, const std::uint32_t timerInterval) noexcept
{
    if (timerHandler == nullptr)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Invalid timer handler: null pointer provided");
        return -1;
    }

    if (initialDelay == 0U)
    {
        timerHandler->OnTimer();
        if (timerInterval > 0U)
        {
            return setMsTimer(timerHandler, timerInterval, timerInterval);
        }
        return 0;
    }

    if (timerHandler->isValidTimerHandler())
    {
        RUNTIME_CORE_RUN_WARNING_LOG("Attempt to set timer that is already active");
        return -1;
    }

    timerHandler->m_timerInterval = timerInterval;
    return setMsTimerImpl(timerHandler, initialDelay);
}

std::int32_t runtime::HierarchicalTimerWheel::ResetMsTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay, const std::uint32_t timerInterval) noexcept
{
    if (timerHandler == nullptr)
    {
        return -1;
    }
    CancelTimer(timerHandler);
    return setMsTimer(timerHandler, initialDelay, timerInterval);
}

void runtime::HierarchicalTimerWheel::Tick() noexcept
{
    m_aryTimerSlot[m_curSlot].Expire();
    m_curSlot = (m_curSlot + 1U) & WHEEL_SLOTS1;
}
