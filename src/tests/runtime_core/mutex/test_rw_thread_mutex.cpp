// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <atomic>
#include <chrono>
#include <thread>

#include <gtest/gtest.h>

#include "runtime_core/mutex/rw_thread_mutex.h"

TEST(RwThreadMutexTest, AllowsReadAndWriteLockPaths)
{
    runtime::RwThreadMutex mutex;
    std::atomic<bool> writerEntered{false};
    std::atomic<bool> readerFinished{false};

    mutex.AcquireRead();
    std::thread writer([&]() {
        mutex.AcquireWrite();
        writerEntered.store(true, std::memory_order_relaxed);
        mutex.ReleaseWrite();
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    EXPECT_FALSE(writerEntered.load(std::memory_order_relaxed));

    mutex.ReleaseRead();
    writer.join();
    EXPECT_TRUE(writerEntered.load(std::memory_order_relaxed));

    std::thread reader([&]() {
        mutex.AcquireRead();
        readerFinished.store(true, std::memory_order_relaxed);
        mutex.ReleaseRead();
    });

    reader.join();
    EXPECT_TRUE(readerFinished.load(std::memory_order_relaxed));
}
