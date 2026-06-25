// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

template <typename T>
runtime::SizeUnboundQueue<T>::SizeUnboundQueue() noexcept
    : m_count(0)
{
}

template <typename T>
inline std::uint32_t runtime::SizeUnboundQueue<T>::Size() const noexcept
{
    return m_count;
}

template <typename T>
inline bool runtime::SizeUnboundQueue<T>::isEmpty() const noexcept
{
    return m_queue.isEmpty();
}

template <typename T>
inline T* runtime::SizeUnboundQueue<T>::Front() noexcept
{
    return m_queue.Front();
}

template <typename T>
inline T* runtime::SizeUnboundQueue<T>::Back() noexcept
{
    return m_queue.Back();
}

template <typename T>
T* runtime::SizeUnboundQueue<T>::PopFront() noexcept
{
    T* node = m_queue.PopFront();

    if (node)
    {
        --m_count;
    }

    return node;
}

template <typename T>
T* runtime::SizeUnboundQueue<T>::PopBack() noexcept
{
    T* node = m_queue.PopBack();

    if (node)
    {
        --m_count;
    }

    return node;
}

template <typename T>
inline std::int32_t runtime::SizeUnboundQueue<T>::Erase(const T* node) noexcept
{
    RUNTIME_CORE_FWD_CALL(m_queue.Erase(node));

    --m_count;

    return 0;
}

template <typename T>
inline void runtime::SizeUnboundQueue<T>::PushBack(T* node) noexcept
{
    m_queue.PushBack(node);
    ++m_count;
}

template <typename T>
inline void runtime::SizeUnboundQueue<T>::PushFront(T* node) noexcept
{
    m_queue.PushFront(node);

    ++m_count;
}

template <typename T>
inline T* runtime::SizeUnboundQueue<T>::Next(const T* node) noexcept
{
    return UnboundQueue<T>::Next(node);
}

template <typename T>
void runtime::SizeUnboundQueue<T>::Clear() noexcept
{
    T* item = PopFront();
    while (item)
    {
        RUNTIME_CORE_DEALLOCATE(item);
        item = PopFront();
    }
}
template <typename T>
bool runtime::SizeUnboundQueue<T>::operator==(const SizeUnboundQueue<T>& other) const noexcept
{
    // Compare sizes first
    if (m_count != other.m_count)
    {
        return false;
    }
    // Compare the underlying queues
    return m_queue == other.m_queue;
}
template <typename T>
bool runtime::SizeUnboundQueue<T>::operator!=(const SizeUnboundQueue<T>& other) const noexcept
{
    return !(*this == other);
}