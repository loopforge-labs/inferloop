// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/mutex/spin_lock.h"

#include <thread>

runtime::SpinLock::SpinLock() noexcept
{
    flag.clear(); // Ensure the flag is cleared
}

void runtime::SpinLock::lock() noexcept
{
    std::uint32_t spin_count = 0;

    while (flag.test_and_set(std::memory_order_acquire))
    {
        if (++spin_count > MAX_SPIN_COUNT)
        {
            // Define a maximum spin count before yielding
            std::this_thread::yield();
            spin_count = 0;
        }
    }
}

runtime::SpinLockGuard::SpinLockGuard(SpinLock& lock) noexcept
    : m_lock(lock)
{
    m_lock.lock();
}

// SpinLockGuard destructor
runtime::SpinLockGuard::~SpinLockGuard() noexcept // Added noexcept to match declaration
{
    m_lock.unlock();
}
