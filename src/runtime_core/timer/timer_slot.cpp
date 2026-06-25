// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"
#include "runtime_core/allocator.h"
#include "runtime_core/log.h"

#include "runtime_core/timer/timer_manager.h"
#include "runtime_core/timer/timer_slot.h"
namespace
{
void ChainNode(runtime::TimerHandlerNode*& head, runtime::TimerHandlerNode* node) noexcept
{
    node->m_next = head;
    head = node;
}
} // namespace

void runtime::TimerSlot::ClearHandlerState(TimerHandler* timerHandler) noexcept
{
    if (timerHandler == nullptr)
    {
        return;
    }

    timerHandler->m_timerSlot = nullptr;
    timerHandler->m_timerHandlerNode = nullptr;
    timerHandler->m_cycleNum = 0;
}

runtime::TimerSlot::TimerSlot() noexcept
    : m_duringExpire(false)
    , m_hierarchicalTimerWheel(nullptr)
    , m_deferredTimerHandlerNode(nullptr)
    , m_newTimerHandlerNode(nullptr)
{
}

void runtime::TimerSlot::Init(HierarchicalTimerWheel* hierarchicalTimerWheel) noexcept
{
    m_hierarchicalTimerWheel = hierarchicalTimerWheel;
}

void runtime::TimerSlot::FlushDeferredNodes(TimerHandlerNode*& head) noexcept
{
    while (head != nullptr)
    {
        TimerHandlerNode* node = head;
        head = node->m_next;
        node->Reset();

        if (node->m_timerHandler == nullptr)
        {
            RUNTIME_CORE_DELETE(node);
            continue;
        }

        node->m_timerHandler->m_timerSlot = this;
        node->m_timerHandler->m_timerHandlerNode = node;
        m_queTimerHandlerNode.PushBack(node);
    }
}

void runtime::TimerSlot::Exit() noexcept
{
    auto* wrapper = m_queTimerHandlerNode.PopFront();
    while (wrapper != nullptr)
    {
        ClearHandlerState(wrapper->m_timerHandler);
        RUNTIME_CORE_DELETE(wrapper);
        wrapper = m_queTimerHandlerNode.PopFront();
    }

    FlushDeferredNodes(m_deferredTimerHandlerNode);
    wrapper = m_queTimerHandlerNode.PopFront();
    while (wrapper != nullptr)
    {
        ClearHandlerState(wrapper->m_timerHandler);
        RUNTIME_CORE_DELETE(wrapper);
        wrapper = m_queTimerHandlerNode.PopFront();
    }

    FlushDeferredNodes(m_newTimerHandlerNode);
    wrapper = m_queTimerHandlerNode.PopFront();
    while (wrapper != nullptr)
    {
        ClearHandlerState(wrapper->m_timerHandler);
        RUNTIME_CORE_DELETE(wrapper);
        wrapper = m_queTimerHandlerNode.PopFront();
    }

    m_duringExpire = false;
    m_hierarchicalTimerWheel = nullptr;
}

void runtime::TimerSlot::AddTimer(TimerHandlerNode* wrapper) noexcept
{
    if (wrapper == nullptr || wrapper->m_timerHandler == nullptr)
    {
        return;
    }

    if (m_duringExpire)
    {
        wrapper->Reset();
        ChainNode(m_newTimerHandlerNode, wrapper);
        return;
    }

    wrapper->m_timerHandler->m_timerSlot = this;
    wrapper->m_timerHandler->m_timerHandlerNode = wrapper;
    m_queTimerHandlerNode.PushBack(wrapper);
}

std::int32_t runtime::TimerSlot::setTimer(TimerHandler* timerHandler) noexcept
{
    auto* wrapper = RUNTIME_CORE_NEW(TimerHandlerNode, timerHandler);
    if (RUNTIME_CORE_UNLIKELY(wrapper == nullptr))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to allocate TimerHandlerNode");
        return -1;
    }

    AddTimer(wrapper);
    return 0;
}

void runtime::TimerSlot::CancelTimer(TimerHandler* timerHandler) noexcept
{
    if (timerHandler == nullptr)
    {
        return;
    }

    TimerHandlerNode* wrapper = timerHandler->m_timerHandlerNode;
    if (wrapper == nullptr)
    {
        return;
    }

    ClearHandlerState(timerHandler);

    if (m_duringExpire)
    {
        wrapper->m_timerHandler = nullptr;
        return;
    }

    m_queTimerHandlerNode.Erase(wrapper);
    RUNTIME_CORE_DELETE(wrapper);
}

void runtime::TimerSlot::Expire() noexcept
{
    m_duringExpire = true;

    auto* wrapper = m_queTimerHandlerNode.PopFront();
    while (wrapper != nullptr)
    {
        TimerHandler* timerHandler = wrapper->m_timerHandler;
        if (timerHandler == nullptr)
        {
            RUNTIME_CORE_DELETE(wrapper);
            wrapper = m_queTimerHandlerNode.PopFront();
            continue;
        }

        if (timerHandler->m_cycleNum > 0U)
        {
            --timerHandler->m_cycleNum;
            wrapper->Reset();
            ChainNode(m_deferredTimerHandlerNode, wrapper);
            wrapper = m_queTimerHandlerNode.PopFront();
            continue;
        }

        timerHandler->OnTimer();
        timerHandler = wrapper->m_timerHandler;

        if (timerHandler == nullptr)
        {
            RUNTIME_CORE_DELETE(wrapper);
            wrapper = m_queTimerHandlerNode.PopFront();
            continue;
        }

        const std::uint32_t nextInterval = timerHandler->m_timerInterval;
        if (nextInterval == 0U)
        {
            ClearHandlerState(timerHandler);
            RUNTIME_CORE_DELETE(wrapper);
            wrapper = m_queTimerHandlerNode.PopFront();
            continue;
        }

        ClearHandlerState(timerHandler);
        wrapper->Reset();
        m_hierarchicalTimerWheel->setMsTimerImpl(wrapper, nextInterval);
        wrapper = m_queTimerHandlerNode.PopFront();
    }

    m_duringExpire = false;
    FlushDeferredNodes(m_deferredTimerHandlerNode);
    FlushDeferredNodes(m_newTimerHandlerNode);
}
