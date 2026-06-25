// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// inline void runtime::SpinLock::lock()
//{
//    while (flag.test_and_set(std::memory_order_acquire));
// }

inline void runtime::SpinLock::unlock() noexcept
{
    flag.clear(std::memory_order_release);
}