// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <atomic>
#include <chrono>
#include <thread>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "runtime_core/event.h"

namespace
{
#ifdef EMBEDDED_ENVIRONMENT
    constexpr int kMinTimeoutMs = 800;
    constexpr int kMaxTimeoutMs = 1500;
    constexpr int kMaxZeroTimeoutMs = 100;
#else
    constexpr int kMinTimeoutMs = 900;
    constexpr int kMaxTimeoutMs = 1100;
    constexpr int kMaxZeroTimeoutMs = 50;
#endif

    class EventTest : public ::testing::Test
    {
    protected:
        runtime::RuntimeEvent event;
    };
}

TEST_F(EventTest, EventApisAreNoexcept)
{
    static_assert(noexcept(runtime::RuntimeEvent{}));
    static_assert(noexcept(std::declval<runtime::RuntimeEvent&>().~RuntimeEvent()));
    static_assert(noexcept(std::declval<runtime::RuntimeEvent&>().Acquire()));
    static_assert(noexcept(std::declval<runtime::RuntimeEvent&>().Release()));
    static_assert(noexcept(std::declval<runtime::RuntimeEvent&>().Wait(0)));
    static_assert(noexcept(std::declval<runtime::RuntimeEvent&>().WaitIndefinitely()));
    static_assert(noexcept(std::declval<runtime::RuntimeEvent&>().Signal()));
    static_assert(noexcept(std::declval<runtime::RuntimeEvent&>().SignalAll()));
}

TEST_F(EventTest, AcquireReleaseAndRepeatedLockingWork)
{
    event.Acquire();
    event.Release();

    for (int i = 0; i < 10; ++i)
    {
        event.Acquire();
        event.Release();
    }

    SUCCEED();
}

TEST_F(EventTest, WaitTimeoutAndImmediateTimeoutBehaveAsExpected)
{
    event.Acquire();
    auto start = std::chrono::steady_clock::now();
    const bool timedResult = event.Wait(1);
    auto end = std::chrono::steady_clock::now();
    event.Release();

    EXPECT_FALSE(timedResult);
    const auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);
    EXPECT_GE(duration.count(), kMinTimeoutMs);
    EXPECT_LE(duration.count(), kMaxTimeoutMs);

    event.Acquire();
    start = std::chrono::steady_clock::now();
    const bool zeroResult = event.Wait(0);
    end = std::chrono::steady_clock::now();
    event.Release();

    EXPECT_FALSE(zeroResult);
    const auto zeroDuration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);
    EXPECT_LE(zeroDuration.count(), kMaxZeroTimeoutMs);
}

TEST_F(EventTest, NegativeTimeoutAndPreSignalDoNotLatchFutureWakeup)
{
    event.Acquire();
    auto start = std::chrono::steady_clock::now();
    const bool negativeResult = event.Wait(-1);
    auto end = std::chrono::steady_clock::now();
    event.Release();

    EXPECT_FALSE(negativeResult);
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);
    EXPECT_LE(duration.count(), kMaxZeroTimeoutMs);

    event.Acquire();
    event.Signal();
    start = std::chrono::steady_clock::now();
    const bool latchedSignal = event.Wait(0);
    end = std::chrono::steady_clock::now();
    event.Release();

    EXPECT_FALSE(latchedSignal);
    duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);
    EXPECT_LE(duration.count(), kMaxZeroTimeoutMs);

    event.Acquire();
    event.SignalAll();
    start = std::chrono::steady_clock::now();
    const bool latchedBroadcast = event.Wait(0);
    end = std::chrono::steady_clock::now();
    event.Release();

    EXPECT_FALSE(latchedBroadcast);
    duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);
    EXPECT_LE(duration.count(), kMaxZeroTimeoutMs);
}

TEST_F(EventTest, SignalWakesTimedWaiterAndDoesNotLatchIntoNextWait)
{
    std::atomic<bool> waiterStarted{false};
    std::atomic<bool> waitCompleted{false};

    std::thread waiterThread([&]() {
        event.Acquire();
        waiterStarted = true;
        const bool result = event.Wait(10);
        waitCompleted = true;
        event.Release();
        EXPECT_TRUE(result);
    });

    while (!waiterStarted.load())
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    event.Signal();
    waiterThread.join();

    EXPECT_TRUE(waitCompleted.load());

    event.Acquire();
    const bool nextWait = event.Wait(0);
    event.Release();
    EXPECT_FALSE(nextWait);
}

TEST_F(EventTest, SignalWakesOneWaiterPerCallAndSignalAllWakesAll)
{
    std::atomic<int> threadsStarted{0};
    std::atomic<int> threadsCompleted{0};
    std::atomic<int> successfulWakeups{0};

    std::vector<std::thread> threads;
    for (int i = 0; i < 2; ++i)
    {
        threads.emplace_back([&]() {
            event.Acquire();
            ++threadsStarted;
            const bool result = event.Wait(10);
            if (result)
            {
                ++successfulWakeups;
            }
            ++threadsCompleted;
            event.Release();
        });
    }

    while (threadsStarted.load() < 2)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    event.Signal();

    for (int i = 0; i < 50 && threadsCompleted.load() == 0; ++i)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    EXPECT_EQ(threadsCompleted.load(), 1);
    EXPECT_EQ(successfulWakeups.load(), 1);

    event.Signal();

    for (auto& thread : threads)
    {
        thread.join();
    }

    EXPECT_EQ(threadsCompleted.load(), 2);
    EXPECT_EQ(successfulWakeups.load(), 2);

    threadsStarted = 0;
    threadsCompleted = 0;
    threads.clear();
    constexpr int kBatchSize = 3;
    for (int i = 0; i < kBatchSize; ++i)
    {
        threads.emplace_back([&]() {
            event.Acquire();
            ++threadsStarted;
            EXPECT_TRUE(event.Wait(10));
            ++threadsCompleted;
            event.Release();
        });
    }

    while (threadsStarted.load() < kBatchSize)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    event.SignalAll();

    for (auto& thread : threads)
    {
        thread.join();
    }

    EXPECT_EQ(threadsCompleted.load(), kBatchSize);
}

TEST_F(EventTest, WaitIndefinitelyAndConcurrentAccessWork)
{
    std::atomic<bool> waiterStarted{false};
    std::atomic<bool> waitCompleted{false};

    std::thread waiterThread([&]() {
        event.Acquire();
        waiterStarted = true;
        event.WaitIndefinitely();
        waitCompleted = true;
        event.Release();
    });

    while (!waiterStarted.load())
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    event.Signal();
    waiterThread.join();
    EXPECT_TRUE(waitCompleted.load());

    std::atomic<int> counter{0};
    constexpr int kThreadCount = 4;
    constexpr int kIterations = 50;
    std::vector<std::thread> threads;
    for (int i = 0; i < kThreadCount; ++i)
    {
        threads.emplace_back([&]() {
            for (int j = 0; j < kIterations; ++j)
            {
                event.Acquire();
                ++counter;
                event.Release();
                if ((j % 10) == 0)
                {
                    event.Signal();
                }
            }
        });
    }

    for (auto& thread : threads)
    {
        thread.join();
    }

    EXPECT_EQ(counter.load(), kThreadCount * kIterations);
}
