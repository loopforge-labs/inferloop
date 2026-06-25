// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/message.h"
#include "runtime_core/mutex/spin_lock.h"

namespace runtime
{
    enum class QUEUE_STATUS : std::uint32_t
    {
        kPushFull = 0U,
        kPushEmpty,
        kPushHasItems,
        kPopEmpty,
        kPopHasItems
    };

    template <typename T>
    class ThreadMutexQueue
    {
    public:
        ThreadMutexQueue() noexcept;
        ~ThreadMutexQueue() noexcept;

        [[nodiscard]] bool PushBack(T* p) noexcept;
        void PopAll(T*& p) noexcept;

    private:
        T* m_front;
        T* m_back;
        SpinLock m_lock;
    };

    template <typename NotifierPolicy>
    class ThreadMutexQueueChannel : public NotifierPolicy
    {
        using queue_type = ThreadMutexQueue<runtime::Message>;
        using pointer = runtime::Message*;

    public:
        QUEUE_STATUS enqueueMessage(pointer msg) noexcept;
        void dequeueMessage(pointer& msg) noexcept;
        void PopAll(runtime::Message*& message) noexcept;

        template <typename Callback>
        void ProcessMessages(Callback&& callback) noexcept;

    private:
        queue_type m_queue;
    };
} // namespace runtime

#include "runtime_core/msg_channel/thread_mutex_msg_queue_channel.inl"
