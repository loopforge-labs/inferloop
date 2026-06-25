// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <atomic>
#include <cstdint>

#include "runtime_core/export.h"

namespace runtime
{
    class RUNTIME_CORE_EXPORT SpinLock
    {
    public:
        SpinLock() noexcept;
        SpinLock(const SpinLock&) = delete;
        SpinLock& operator=(const SpinLock&) = delete;
        SpinLock(SpinLock&&) = delete;
        SpinLock& operator=(SpinLock&&) = delete;
        void lock() noexcept;
        inline void unlock() noexcept;

    private:
        alignas(64) std::atomic_flag flag = ATOMIC_FLAG_INIT; // ATOMIC_FLAG_INIT is fine, constructor also clears.
        static constexpr std::uint32_t MAX_SPIN_COUNT = 128;
    };

    class RUNTIME_CORE_EXPORT SpinLockGuard
    {
    public:
        explicit SpinLockGuard(SpinLock& lock) noexcept;
        ~SpinLockGuard() noexcept;

        // Disable copy and assignment
        SpinLockGuard(const SpinLockGuard&) = delete;
        SpinLockGuard& operator=(const SpinLockGuard&) = delete;

    private:
        SpinLock& m_lock;
    };
} // namespace runtime

#include "runtime_core/mutex/spin_lock.inl"
