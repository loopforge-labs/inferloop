// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <array>
#include <atomic>
#include <chrono>
#include <thread>

#include <sys/prctl.h>

#include <gtest/gtest.h>

#include "runtime_core/os/os_def.h"
#include "runtime_core/thread_manager.h"

namespace
{
    void SetAtomicValue(void* arg) noexcept
    {
        auto* value = static_cast<std::atomic<int>*>(arg);
        value->store(42, std::memory_order_release);
    }

    void NotifyDone(void* arg) noexcept
    {
        auto* done = static_cast<std::atomic<bool>*>(arg);
        done->store(true, std::memory_order_release);
    }
}

TEST(ThreadManagerTest, CreateJoinableThreadRunsCallbackAndJoinInvalidatesHandle)
{
    std::atomic<int> value{0};
    runtime::ThreadManager::ThreadHandle handle;

    ASSERT_EQ(runtime::ThreadManager::CreateThread(handle.getRef(),
                                                   SetAtomicValue,
                                                   &value,
                                                   0U,
                                                   runtime::ThreadManager::ThreadJoinPolicy::kJoinable),
              0);
    EXPECT_TRUE(handle.isValid());

    EXPECT_EQ(handle.Join(), 0);
    EXPECT_FALSE(handle.isValid());
    EXPECT_EQ(value.load(std::memory_order_acquire), 42);
}

TEST(ThreadManagerTest, DetachedThreadCompletesWithoutJoinHandleOwnership)
{
    std::atomic<bool> done{false};
    runtime::ThreadManager::thread_handle rawHandle = INVALID_THREAD_HANDLE;

    ASSERT_EQ(runtime::ThreadManager::CreateThread(rawHandle,
                                                   NotifyDone,
                                                   &done,
                                                   runtime::ThreadManager::kMinStackSize,
                                                   runtime::ThreadManager::ThreadJoinPolicy::kDetached),
              0);

    for (int i = 0; i < 100 && !done.load(std::memory_order_acquire); ++i)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    EXPECT_TRUE(done.load(std::memory_order_acquire));
}

TEST(ThreadManagerTest, ThreadHandleSupportsMoveSwapDetachAndInvalidJoin)
{
    std::atomic<int> first{0};
    std::atomic<int> second{0};
    runtime::ThreadManager::ThreadHandle handleA;
    runtime::ThreadManager::ThreadHandle handleB;

    ASSERT_EQ(runtime::ThreadManager::CreateThread(handleA.getRef(),
                                                   SetAtomicValue,
                                                   &first,
                                                   runtime::ThreadManager::kMinStackSize,
                                                   runtime::ThreadManager::ThreadJoinPolicy::kJoinable),
              0);
    ASSERT_EQ(runtime::ThreadManager::CreateThread(handleB.getRef(),
                                                   SetAtomicValue,
                                                   &second,
                                                   runtime::ThreadManager::kMinStackSize,
                                                   runtime::ThreadManager::ThreadJoinPolicy::kJoinable),
              0);

    runtime::ThreadManager::ThreadHandle moved(std::move(handleA));
    EXPECT_FALSE(handleA.isValid());
    EXPECT_TRUE(moved.isValid());

    const auto movedRaw = moved.Get();
    const auto bRaw = handleB.Get();
    moved.swap(handleB);
    EXPECT_EQ(moved.Get(), bRaw);
    EXPECT_EQ(handleB.Get(), movedRaw);

    EXPECT_EQ(moved.Join(), 0);
    EXPECT_EQ(handleB.Join(), 0);

    runtime::ThreadManager::ThreadHandle detachHandle;
    std::atomic<bool> detachedDone{false};
    ASSERT_EQ(runtime::ThreadManager::CreateThread(detachHandle.getRef(),
                                                   NotifyDone,
                                                   &detachedDone,
                                                   runtime::ThreadManager::kMinStackSize,
                                                   runtime::ThreadManager::ThreadJoinPolicy::kJoinable),
              0);
    detachHandle.Detach();
    EXPECT_FALSE(detachHandle.isValid());

    for (int i = 0; i < 100 && !detachedDone.load(std::memory_order_acquire); ++i)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    EXPECT_TRUE(detachedDone.load(std::memory_order_acquire));

    runtime::ThreadManager::thread_handle invalid = INVALID_THREAD_HANDLE;
    EXPECT_EQ(runtime::ThreadManager::JoinAndCloseThread(invalid), 0);
}

TEST(ThreadManagerTest, SetCurrentThreadNameTruncatesToLinuxLimit)
{
    std::array<char, 16> original{};
    ASSERT_EQ(::prctl(PR_GET_NAME, original.data()), 0);

    runtime::ThreadManager::setCurrentThreadName("thread-name-longer-than-linux-limit");

    std::array<char, 16> current{};
    ASSERT_EQ(::prctl(PR_GET_NAME, current.data()), 0);
    EXPECT_STREQ(current.data(), "thread-name-lon");

    runtime::ThreadManager::setCurrentThreadName(original.data());
}
