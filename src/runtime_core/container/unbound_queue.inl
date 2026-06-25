// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/project_assert.h"

template <typename T>
runtime::UnboundQueue<T>::UnboundQueue() noexcept
    : m_front(nullptr)
    , m_back(nullptr)
{
}

template <typename T>
std::uint32_t runtime::UnboundQueue<T>::Size() const noexcept
{
    if (isEmpty())
    {
        return 0;
    }
    T* item = m_front;
    std::uint32_t n = 0;

    while (item)
    {
        ++n;
        item = item->m_next;
    }

    return n;
}

template <typename T>
bool runtime::UnboundQueue<T>::isEmpty() const noexcept
{
#if !defined(NDEBUG)
    if (nullptr == m_front)
    {
        RUNTIME_CORE_ASSERT(nullptr == m_back);
    }
#endif

    return nullptr == m_front;
}

template <typename T>
inline T* runtime::UnboundQueue<T>::Front() noexcept
{
    return m_front;
}

template <typename T>
inline T* runtime::UnboundQueue<T>::Back() noexcept
{
    return m_back;
}

template <typename T>
T* runtime::UnboundQueue<T>::PopFront() noexcept
{
    if (m_front)
    {
        RUNTIME_CORE_ASSERT(m_back);

        T* node = m_front;

        m_front = m_front->m_next;
        if (!m_front)
        {
            RUNTIME_CORE_ASSERT(m_back == node);
            m_back = nullptr;
        }
        node->m_next = nullptr;

        return node;
    }

    RUNTIME_CORE_ASSERT(m_back == nullptr);

    return nullptr;
}

template <typename T>
T* runtime::UnboundQueue<T>::PopBack() noexcept
{
    if (m_back)
    {
        RUNTIME_CORE_ASSERT(m_front);

        T* node = m_back;

        // If there's only one element
        if (m_front == m_back)
        {
            m_front = nullptr;
            m_back = nullptr;
        }
        else
        {
            // Find the second-to-last node
            T* prev = m_front;
            while (prev->m_next != m_back)
            {
                prev = prev->m_next;
            }
            // Update the new back node
            prev->m_next = nullptr;
            m_back = prev;
        }
        node->m_next = nullptr;

        return node;
    }

    RUNTIME_CORE_ASSERT(m_front == nullptr);

    return nullptr;
}

template <typename T>
void runtime::UnboundQueue<T>::PushBack(T* node) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(node == nullptr))
    {
        return;
    }

    if (m_back)
    {
        RUNTIME_CORE_ASSERT(nullptr == m_back->m_next);

        node->m_next = nullptr;
        m_back->m_next = node;
        m_back = node;
    }
    else
    {
        RUNTIME_CORE_ASSERT(m_front == nullptr);

        m_front = node;
        m_back = node;
        node->m_next = nullptr;
    }
}

template <typename T>
void runtime::UnboundQueue<T>::PushFront(T* node) noexcept
{
    RUNTIME_CORE_ASSERT(node);

    if (m_front)
    {
        node->m_next = m_front;
        m_front = node;
    }
    else
    {
        RUNTIME_CORE_ASSERT(m_back == nullptr);

        m_front = node;
        m_back = node;
        node->m_next = nullptr;
    }
}

template <typename T>
std::int32_t runtime::UnboundQueue<T>::Erase(const T* node) noexcept
{
    if (m_front)
    {
        if (m_front == node)
        {
            m_front = m_front->m_next;
            if (!m_front)
            {
                m_back = nullptr;
            }

            return 0;
        }
        T* preNode = m_front;
        T* nextNode = preNode->m_next;

        while (nextNode)
        {
            if (nextNode == node)
            {
                preNode->m_next = nextNode->m_next;
                if (m_back == nextNode)
                {
                    m_back = preNode;
                }

                return 0;
            }
            preNode = nextNode;
            nextNode = nextNode->m_next;
        }
    }

    return -1;
}

template <typename T>
void runtime::UnboundQueue<T>::Clear() noexcept
{
    T* item = PopFront();
    while (item)
    {
        RUNTIME_CORE_DEALLOCATE(item);
        item = PopFront();
    }
}

template <typename T>
T* runtime::UnboundQueue<T>::Next(const T* node) noexcept
{
    if (node)
    {
        return node->m_next;
    }
    return nullptr;
}
template <typename T>
bool runtime::UnboundQueue<T>::operator==(const UnboundQueue<T>& other) const noexcept
{
    // Compare sizes first
    if (Size() != other.Size())
    {
        return false;
    }
    // Compare elements
    T* thisNode = m_front;
    T* otherNode = other.m_front;
    while (thisNode && otherNode)
    {
        if (!(*thisNode == *otherNode))
        {
            return false;
        }
        thisNode = thisNode->m_next;
        otherNode = otherNode->m_next;
    }
    return thisNode == nullptr && otherNode == nullptr;
}
template <typename T>
bool runtime::UnboundQueue<T>::operator!=(const UnboundQueue<T>& other) const noexcept
{
    return !(*this == other);
}
