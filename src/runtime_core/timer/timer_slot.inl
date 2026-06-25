// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/project_assert.h"

inline runtime::TimerSlot::TimerHandlerNodeQueue::TimerHandlerNodeQueue() noexcept
    : m_front(nullptr)
    , m_back(nullptr)
{
}

inline bool runtime::TimerSlot::TimerHandlerNodeQueue::isEmpty() const noexcept
{
    RUNTIME_CORE_ASSERT((m_front == nullptr) == (m_back == nullptr));
    return m_front == nullptr;
}

inline void runtime::TimerSlot::TimerHandlerNodeQueue::PushBack(TimerHandlerNode* node) noexcept
{
    RUNTIME_CORE_ASSERT(node != nullptr);
    RUNTIME_CORE_ASSERT(node->m_prev == nullptr);
    RUNTIME_CORE_ASSERT(node->m_next == nullptr);

    node->m_prev = m_back;
    node->m_next = nullptr;

    if (m_back != nullptr)
    {
        m_back->m_next = node;
    }
    else
    {
        m_front = node;
    }

    m_back = node;
}

inline runtime::TimerHandlerNode* runtime::TimerSlot::TimerHandlerNodeQueue::PopFront() noexcept
{
    if (m_front == nullptr)
    {
        return nullptr;
    }

    TimerHandlerNode* node = m_front;
    m_front = node->m_next;

    if (m_front != nullptr)
    {
        m_front->m_prev = nullptr;
    }
    else
    {
        m_back = nullptr;
    }

    node->m_prev = nullptr;
    node->m_next = nullptr;
    return node;
}

inline void runtime::TimerSlot::TimerHandlerNodeQueue::Erase(TimerHandlerNode* node) noexcept
{
    RUNTIME_CORE_ASSERT(node != nullptr);

    if (node->m_prev != nullptr)
    {
        node->m_prev->m_next = node->m_next;
    }
    else
    {
        m_front = node->m_next;
    }

    if (node->m_next != nullptr)
    {
        node->m_next->m_prev = node->m_prev;
    }
    else
    {
        m_back = node->m_prev;
    }

    node->m_prev = nullptr;
    node->m_next = nullptr;
}

inline bool runtime::TimerSlot::isEmpty() const noexcept
{
    return m_queTimerHandlerNode.isEmpty()
        && m_deferredTimerHandlerNode == nullptr
        && m_newTimerHandlerNode == nullptr;
}

inline bool runtime::TimerSlot::isDuringExpire() const noexcept
{
    return m_duringExpire;
}
