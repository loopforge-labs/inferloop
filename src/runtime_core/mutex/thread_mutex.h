// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/export.h"

#include <pthread.h>

namespace runtime
{
    class RUNTIME_CORE_EXPORT ThreadMutex
    {
    public:
        using MUTEX_TYPE = ThreadMutex;

        ThreadMutex() noexcept;
        ~ThreadMutex() noexcept;

        ThreadMutex(const ThreadMutex&) = delete;
        ThreadMutex& operator=(const ThreadMutex&) = delete;
        ThreadMutex(ThreadMutex&&) = delete;
        ThreadMutex& operator=(ThreadMutex&&) = delete;
        void Acquire() noexcept;
        void Release() noexcept;

        void AcquireRead() noexcept;
        void AcquireWrite() noexcept;
        void ReleaseRead() noexcept;
        void ReleaseWrite() noexcept;

    private:
        pthread_mutex_t m_mutex;
    };
} // namespace runtime

#include "runtime_core/mutex/thread_mutex.inl"
