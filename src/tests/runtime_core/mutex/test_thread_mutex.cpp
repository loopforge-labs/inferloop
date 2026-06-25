// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>
#include <thread>

#include <gtest/gtest.h>

#include "runtime_core/mutex/guard.h"
#include "runtime_core/mutex/thread_mutex.h"

TEST(ThreadMutexTest, GuardProtectsSharedCounter)
{
    runtime::ThreadMutex mutex;
    std::int32_t counter = 0;

    auto worker = [&]() {
        for (int i = 0; i < 1000; ++i) {
            runtime::MutexGuard<runtime::ThreadMutex> guard(mutex);
            ++counter;
        }
    };

    std::thread first(worker);
    std::thread second(worker);
    first.join();
    second.join();

    EXPECT_EQ(counter, 2000);
}
