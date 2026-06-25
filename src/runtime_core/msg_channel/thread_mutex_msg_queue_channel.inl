// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

template <typename T>
runtime::ThreadMutexQueue<T>::ThreadMutexQueue() noexcept
    : m_front{}
    , m_back{}
    , m_lock{}
{
}

template <typename T>
runtime::ThreadMutexQueue<T>::~ThreadMutexQueue() noexcept
{
}

template <typename T>
bool runtime::ThreadMutexQueue<T>::PushBack(T* p) noexcept
{
    if (p == nullptr)
    {
        return false;
    }

    p->m_next = nullptr;

    SpinLockGuard guard(m_lock);

    const bool first = (m_back == nullptr);

    if (m_back)
    {
        m_back->m_next = p;
        m_back = p;
    }
    else
    {
        m_front = p;
        m_back = p;
    }

    return first;
}

template <typename T>
void runtime::ThreadMutexQueue<T>::PopAll(T*& p) noexcept
{
    SpinLockGuard guard(m_lock);

    p = m_front;
    m_front = nullptr;
    m_back = nullptr;
}

template <typename NotifierPolicy>
inline runtime::QUEUE_STATUS runtime::ThreadMutexQueueChannel<NotifierPolicy>::enqueueMessage(pointer msg) noexcept
{
    if (m_queue.PushBack(msg))
    {
        this->Notify();

        return runtime::QUEUE_STATUS::kPushEmpty;
    }

    return runtime::QUEUE_STATUS::kPushHasItems;
}

template <typename NotifierPolicy>
inline void runtime::ThreadMutexQueueChannel<NotifierPolicy>::dequeueMessage(pointer& msg) noexcept
{
    this->Recv();

    m_queue.PopAll(msg);
}

template <typename NotifierPolicy>
inline void runtime::ThreadMutexQueueChannel<NotifierPolicy>::PopAll(pointer& message) noexcept
{
    m_queue.PopAll(message);
}

template <typename NotifierPolicy>
template <typename Callback>
inline void runtime::ThreadMutexQueueChannel<NotifierPolicy>::ProcessMessages(Callback&& callback) noexcept
{
    this->Recv();

    pointer message = nullptr;
    m_queue.PopAll(message);

    while (message)
    {
        pointer next = message->m_next;
        callback(message);
        message = next;
    }
}
