// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

namespace runtime
{
    template <typename RUNTIME_CORE_MUTEX_TYPE>
    class MutexGuard
    {
    public:
        explicit MutexGuard(RUNTIME_CORE_MUTEX_TYPE& mutex) noexcept;
        ~MutexGuard() noexcept;

        MutexGuard(const MutexGuard&) = delete;
        MutexGuard& operator=(const MutexGuard&) = delete;
        MutexGuard(MutexGuard&&) = delete;
        MutexGuard& operator=(MutexGuard&&) = delete;

    private:
        RUNTIME_CORE_MUTEX_TYPE& m_mutex;
    };
} // namespace runtime

#include "runtime_core/mutex/guard.inl"