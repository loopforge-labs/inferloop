// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "runtime_core/sync_msg_register.h"

namespace
{
    class SyncMsgRegisterTest : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            registry = &runtime::SyncMessageRegistry::Instance();
            ASSERT_NE(registry, nullptr);
        }

        runtime::SyncMessageRegistry* registry{nullptr};
    };
}

TEST_F(SyncMsgRegisterTest, InstanceIsSingletonAndContextStartsUnprocessed)
{
    EXPECT_EQ(&runtime::SyncMessageRegistry::Instance(), registry);

    runtime::SyncMessageRegistry::SyncMessageContext context;
    EXPECT_FALSE(context.isProcessed());
}

TEST_F(SyncMsgRegisterTest, WaitTimeoutSecondsStaysWithinDocumentedBounds)
{
    const std::uint32_t timeout = runtime::SyncMessageRegistry::SyncMessageContext::getWaitTimeoutSeconds();
    EXPECT_GE(timeout, 1U);
    EXPECT_LE(timeout, 1800U);
}

TEST_F(SyncMsgRegisterTest, RegisterUnregisterAndUniqueIdsWork)
{
    runtime::SyncMessageRegistry::SyncMessageContext context;
    const std::uint32_t msgId = registry->RegSyncMsg(context);
    EXPECT_NE(msgId, 0U);
    EXPECT_EQ(registry->UnregisterSyncMsg(msgId), 0);
    EXPECT_EQ(registry->UnregisterSyncMsg(msgId), -1);

    constexpr int kCount = 32;
    std::vector<runtime::SyncMessageRegistry::SyncMessageContext> contexts(kCount);
    std::vector<std::uint32_t> ids;
    ids.reserve(kCount);

    for (auto& ctx : contexts)
    {
        const std::uint32_t id = registry->RegSyncMsg(ctx);
        ASSERT_NE(id, 0U);
        ids.push_back(id);
    }

    std::sort(ids.begin(), ids.end());
    EXPECT_EQ(std::unique(ids.begin(), ids.end()), ids.end());

    for (const std::uint32_t id : ids)
    {
        EXPECT_EQ(registry->UnregisterSyncMsg(id), 0);
    }
}

TEST_F(SyncMsgRegisterTest, SignalWakesWaitingContextAndPropagatesProcessedFlag)
{
    runtime::SyncMessageRegistry::SyncMessageContext context;
    const std::uint32_t msgId = registry->RegSyncMsg(context);
    ASSERT_NE(msgId, 0U);

    std::atomic<bool> waiterStarted{false};
    std::thread waiter([&]() {
        context.Acquire();
        waiterStarted = true;
        const auto result = context.Wait();
        context.Release();
        EXPECT_EQ(result, runtime::SyncMessageRegistry::SyncMessageContext::WaitResult::SUCCESS);
        EXPECT_TRUE(context.isProcessed());
    });

    while (!waiterStarted.load())
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    registry->Signal(msgId, true);

    waiter.join();
    EXPECT_EQ(registry->UnregisterSyncMsg(msgId), 0);
}

TEST_F(SyncMsgRegisterTest, SignalCanWakeWithFalseProcessedFlagAndMissingIdsAreIgnored)
{
    runtime::SyncMessageRegistry::SyncMessageContext context;
    const std::uint32_t msgId = registry->RegSyncMsg(context);
    ASSERT_NE(msgId, 0U);

    std::atomic<bool> waiterStarted{false};
    std::thread waiter([&]() {
        context.Acquire();
        waiterStarted = true;
        const auto result = context.Wait();
        context.Release();
        EXPECT_EQ(result, runtime::SyncMessageRegistry::SyncMessageContext::WaitResult::SUCCESS);
        EXPECT_FALSE(context.isProcessed());
    });

    while (!waiterStarted.load())
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    registry->Signal(msgId, false);
    registry->Signal(999999U, true);

    waiter.join();
    EXPECT_EQ(registry->UnregisterSyncMsg(msgId), 0);
}

TEST_F(SyncMsgRegisterTest, DirectContextSignalWakesWithoutRegistering)
{
    runtime::SyncMessageRegistry::SyncMessageContext context;
    std::atomic<bool> waiterStarted{false};
    std::thread waiter([&]() {
        context.Acquire();
        waiterStarted = true;
        const auto waitResult = context.Wait();
        context.Release();
        EXPECT_EQ(waitResult, runtime::SyncMessageRegistry::SyncMessageContext::WaitResult::SUCCESS);
    });

    while (!waiterStarted.load())
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    context.Signal();

    waiter.join();
    EXPECT_FALSE(context.isProcessed());
}
