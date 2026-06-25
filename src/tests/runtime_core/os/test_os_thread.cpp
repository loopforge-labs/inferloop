// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>
#include <atomic>
#include <pthread.h>
#include <unistd.h>

#include <gtest/gtest.h>

#include "runtime_core/os/os_thread.h"

TEST(OsThreadTest, ThreadSelfAndProcessIdMatchSystemValues)
{
    EXPECT_TRUE(::pthread_equal(runtime::socket::ThreadSelf(), ::pthread_self()));
    EXPECT_EQ(runtime::socket::ProcessId(), ::getpid());
}

TEST(OsThreadTest, ThreadApisRemainCallableInsideRawPthreadContext)
{
    std::atomic<bool> threadSelfMatches{false};
    struct ThreadState
    {
        std::atomic<bool>* threadSelfMatches;
    } state{&threadSelfMatches};

    pthread_t thread{};
    ASSERT_EQ(::pthread_create(&thread, nullptr,
        [](void* arg) -> void* {
            auto* states = static_cast<ThreadState*>(arg);
            states->threadSelfMatches->store(
                ::pthread_equal(runtime::socket::ThreadSelf(), ::pthread_self()) != 0,
                std::memory_order_relaxed);
            return nullptr;
        },
        &state), 0);

    void* result = nullptr;
    ASSERT_EQ(::pthread_join(thread, &result), 0);

    EXPECT_TRUE(threadSelfMatches.load(std::memory_order_relaxed));
    EXPECT_TRUE(noexcept(runtime::socket::PthreadExit()));
}
