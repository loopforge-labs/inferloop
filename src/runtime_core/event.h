// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/export.h"

#include <pthread.h>

namespace runtime
{
    class RUNTIME_CORE_EXPORT RuntimeEvent
    {
    public:
        RuntimeEvent() noexcept;
        ~RuntimeEvent() noexcept;

        void Acquire() noexcept;
        void Release() noexcept;
        bool Wait(const time_t sec) noexcept;
        void WaitIndefinitely() noexcept;
        void Signal() noexcept;
        void SignalAll() noexcept;

    private:
        pthread_mutex_t m_mutex;
        pthread_cond_t m_cond;
    };
} // namespace runtime
