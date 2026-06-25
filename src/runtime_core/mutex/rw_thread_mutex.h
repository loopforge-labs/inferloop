// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/export.h"

#include <pthread.h>

#include "runtime_core/mutex/thread_mutex.h"

namespace runtime
{
    class RUNTIME_CORE_EXPORT RwThreadMutex
    {
        using runtime_rw_thread_mutex_t = pthread_rwlock_t;

    public:
        using MUTEX_TYPE = RwThreadMutex;

        RwThreadMutex() noexcept;
        ~RwThreadMutex() noexcept;

        RwThreadMutex(const RwThreadMutex&) = delete;
        RwThreadMutex& operator=(const RwThreadMutex&) = delete;
        RwThreadMutex(RwThreadMutex&&) = delete;
        RwThreadMutex& operator=(RwThreadMutex&&) = delete;
        void AcquireRead() noexcept;
        void AcquireWrite() noexcept;
        void ReleaseRead() noexcept;
        void ReleaseWrite() noexcept;

    private:
        runtime_rw_thread_mutex_t m_rwMutex;
    };
} // namespace runtime

#include "runtime_core/mutex/rw_thread_mutex.inl"
