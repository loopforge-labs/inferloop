// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/project_assert.h"

#include "runtime_core/timer/timer_handler_node.h"
#include "runtime_core/timer/timer_slot.h"
#include "runtime_core/timer/timer_handler.h"

runtime::TimerHandler::TimerHandler() noexcept
    : m_timerInterval(0)
    , m_cycleNum(0)
    , m_timerSlot(nullptr)
    , m_timerHandlerNode(nullptr)
{
}

runtime::TimerHandler::~TimerHandler() noexcept
{
    // RAII: automatically cancel timer on destruction if still active
    if (this->isValidTimerHandler())
    {
        this->CancelTimer();
    }
    RUNTIME_CORE_ASSERT(this->isInvalidTimerHandler());
}

void runtime::TimerHandler::CancelTimer() noexcept
{
    // Safe to call multiple times - noop if timer is not registered
    if (m_timerSlot)
    {
        m_timerSlot->CancelTimer(this);
    }
}
