// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/timer/timer_handler.h"
#include "runtime_core/timer/timer_handler_node.h"

runtime::TimerHandlerNode::TimerHandlerNode() noexcept
    : m_timerHandler(nullptr)
    , m_prev(nullptr)
    , m_next(nullptr)
{
}

runtime::TimerHandlerNode::TimerHandlerNode(TimerHandler* timerHandler) noexcept
    : m_timerHandler(timerHandler)
    , m_prev(nullptr)
    , m_next(nullptr)
{
}

void runtime::TimerHandlerNode::Reset() noexcept
{
    m_prev = nullptr;
    m_next = nullptr;
}
