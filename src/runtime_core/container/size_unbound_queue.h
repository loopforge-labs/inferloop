// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/container/unbound_queue.h"

namespace runtime
{
    template <typename T>
    class SizeUnboundQueue
    {
    public:
        SizeUnboundQueue() noexcept;

        [[nodiscard]] inline std::uint32_t Size() const noexcept;
        [[nodiscard]] inline bool isEmpty() const noexcept;
        inline T* Front() noexcept;
        inline T* Back() noexcept;
        static inline T* Next(const T* node) noexcept;
        T* PopFront() noexcept;
        T* PopBack() noexcept;
        inline void PushBack(T* node) noexcept;
        inline void PushFront(T* node) noexcept;
        inline std::int32_t Erase(const T* node) noexcept;
        void Clear() noexcept;

        bool operator==(const SizeUnboundQueue<T>& other) const noexcept;
        bool operator!=(const SizeUnboundQueue<T>& other) const noexcept;

    private:
        std::uint32_t m_count;
        UnboundQueue<T> m_queue;
    };
} // namespace runtime
#include "runtime_core/container/size_unbound_queue.inl"
