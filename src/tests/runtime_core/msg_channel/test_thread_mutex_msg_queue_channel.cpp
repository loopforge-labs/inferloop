// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstring>
#include <vector>

#include <gtest/gtest.h>

#include "runtime_core/msg_channel/thread_mutex_msg_queue_channel.h"

namespace
{
    struct FakeNotifier
    {
        void Notify() noexcept
        {
            ++notifyCalls;
        }

        void Recv() noexcept
        {
            ++recvCalls;
        }

        int notifyCalls{0};
        int recvCalls{0};
    };

    using TestChannel = runtime::ThreadMutexQueueChannel<FakeNotifier>;
}

TEST(ThreadMutexQueueChannelTest, EnqueueDequeueAndPopAllPreserveMessageOrder)
{
    TestChannel channel;
    auto* first = runtime::newMessage(0U);
    auto* second = runtime::newMessage(0U);
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);

    first->setMsgType(101U);
    second->setMsgType(202U);

    EXPECT_EQ(channel.enqueueMessage(first), runtime::QUEUE_STATUS::kPushEmpty);
    EXPECT_EQ(channel.notifyCalls, 1);
    EXPECT_EQ(channel.enqueueMessage(second), runtime::QUEUE_STATUS::kPushHasItems);
    EXPECT_EQ(channel.notifyCalls, 1);

    runtime::Message* head = nullptr;
    channel.dequeueMessage(head);
    EXPECT_EQ(channel.recvCalls, 1);
    ASSERT_NE(head, nullptr);
    ASSERT_EQ(head, first);
    ASSERT_EQ(head->m_next, second);

    runtime::deleteMessage(second);
    runtime::deleteMessage(first);

    runtime::Message* empty = reinterpret_cast<runtime::Message*>(0x1);
    channel.PopAll(empty);
    EXPECT_EQ(empty, nullptr);
}

TEST(ThreadMutexQueueChannelTest, ProcessMessagesDrainsQueueAndInvokesCallbackInSequence)
{
    TestChannel channel;
    auto* first = runtime::newMessage(0U);
    auto* second = runtime::newMessage(0U);
    auto* third = runtime::newMessage(0U);
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);
    ASSERT_NE(third, nullptr);

    first->setMsgType(1U);
    second->setMsgType(2U);
    third->setMsgType(3U);

    ASSERT_EQ(channel.enqueueMessage(first), runtime::QUEUE_STATUS::kPushEmpty);
    ASSERT_EQ(channel.enqueueMessage(second), runtime::QUEUE_STATUS::kPushHasItems);
    ASSERT_EQ(channel.enqueueMessage(third), runtime::QUEUE_STATUS::kPushHasItems);

    std::vector<std::uint16_t> order;
    channel.ProcessMessages([&](runtime::Message* message) noexcept {
        order.push_back(message->getMsgType());
        runtime::deleteMessage(message);
    });

    EXPECT_EQ(channel.recvCalls, 1);
    ASSERT_EQ(order.size(), 3U);
    EXPECT_EQ(order[0], 1U);
    EXPECT_EQ(order[1], 2U);
    EXPECT_EQ(order[2], 3U);

    runtime::Message* remaining = reinterpret_cast<runtime::Message*>(0x1);
    channel.PopAll(remaining);
    EXPECT_EQ(remaining, nullptr);
}

TEST(ThreadMutexQueueChannelTest, NullMessagesAreRejectedWithoutNotifierTraffic)
{
    TestChannel channel;

    EXPECT_EQ(channel.enqueueMessage(nullptr), runtime::QUEUE_STATUS::kPushHasItems);
    EXPECT_EQ(channel.notifyCalls, 0);

    runtime::Message* head = reinterpret_cast<runtime::Message*>(0x1);
    channel.dequeueMessage(head);
    EXPECT_EQ(channel.recvCalls, 1);
    EXPECT_EQ(head, nullptr);
}
