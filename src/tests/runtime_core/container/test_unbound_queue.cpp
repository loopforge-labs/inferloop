// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <vector>

#include <gtest/gtest.h>

#include "runtime_core/allocator.h"
#include "runtime_core/container/unbound_queue.h"

namespace
{
    struct QueueNode
    {
        explicit QueueNode(const int v) noexcept
            : value(v)
        {
        }

        bool operator==(const QueueNode& other) const noexcept
        {
            return value == other.value;
        }

        int value{0};
        QueueNode* m_next{nullptr};
    };
}

TEST(UnboundQueueTest, PushPopEraseAndNextTrackQueueTopology)
{
    runtime::UnboundQueue<QueueNode> queue;
    QueueNode first(1);
    QueueNode second(2);
    QueueNode third(3);

    EXPECT_TRUE(queue.isEmpty());
    EXPECT_EQ(queue.Size(), 0U);
    EXPECT_EQ(queue.PopFront(), nullptr);
    EXPECT_EQ(queue.PopBack(), nullptr);
    EXPECT_EQ(runtime::UnboundQueue<QueueNode>::Next(nullptr), nullptr);

    queue.PushBack(&first);
    queue.PushBack(&second);
    queue.PushFront(&third);

    EXPECT_EQ(queue.Size(), 3U);
    EXPECT_EQ(queue.Front(), &third);
    EXPECT_EQ(queue.Back(), &second);
    EXPECT_EQ(runtime::UnboundQueue<QueueNode>::Next(&third), &first);
    EXPECT_EQ(runtime::UnboundQueue<QueueNode>::Next(&second), nullptr);

    EXPECT_EQ(queue.Erase(&first), 0);
    EXPECT_EQ(queue.Size(), 2U);
    EXPECT_EQ(queue.Front(), &third);
    EXPECT_EQ(queue.Back(), &second);
    EXPECT_EQ(queue.Erase(&first), -1);

    EXPECT_EQ(queue.PopBack(), &second);
    EXPECT_EQ(queue.PopFront(), &third);
    EXPECT_TRUE(queue.isEmpty());
}

TEST(UnboundQueueTest, EqualityUsesElementOrderAndClearDeletesOwnedNodes)
{
    runtime::UnboundQueue<QueueNode> first;
    runtime::UnboundQueue<QueueNode> second;

    auto* a1 = RUNTIME_CORE_ALLOCATE(QueueNode, 10);
    auto* a2 = RUNTIME_CORE_ALLOCATE(QueueNode, 20);
    auto* b1 = RUNTIME_CORE_ALLOCATE(QueueNode, 10);
    auto* b2 = RUNTIME_CORE_ALLOCATE(QueueNode, 20);
    auto* c1 = RUNTIME_CORE_ALLOCATE(QueueNode, 30);

    ASSERT_NE(a1, nullptr);
    ASSERT_NE(a2, nullptr);
    ASSERT_NE(b1, nullptr);
    ASSERT_NE(b2, nullptr);
    ASSERT_NE(c1, nullptr);

    first.PushBack(a1);
    first.PushBack(a2);
    second.PushBack(b1);
    second.PushBack(b2);

    EXPECT_TRUE(first == second);
    EXPECT_FALSE(first != second);

    second.PushBack(c1);
    EXPECT_FALSE(first == second);
    EXPECT_TRUE(first != second);

    first.Clear();
    second.Clear();
    EXPECT_TRUE(first.isEmpty());
    EXPECT_TRUE(second.isEmpty());
}
