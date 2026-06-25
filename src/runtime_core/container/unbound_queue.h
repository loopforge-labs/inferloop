// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

namespace runtime
{
    template <typename T>
    class UnboundQueue
    {
        static_assert(std::is_same_v<decltype(T::m_next), T*>, "T must have a member T* m_next");

    public:
        UnboundQueue() noexcept;

        [[nodiscard]] std::uint32_t Size() const noexcept;
        [[nodiscard]] bool isEmpty() const noexcept;
        inline T* Front() noexcept;
        inline T* Back() noexcept;
        static T* Next(const T* node) noexcept;
        T* PopFront() noexcept;
        T* PopBack() noexcept;
        void PushBack(T* node) noexcept;
        void PushFront(T* node) noexcept;
        std::int32_t Erase(const T* node) noexcept;
        void Clear() noexcept;

        bool operator==(const UnboundQueue<T>& other) const noexcept;
        bool operator!=(const UnboundQueue<T>& other) const noexcept;

    private:
        T* m_front;
        T* m_back;
    };
} // namespace runtime
#include "runtime_core/container/unbound_queue.inl"
