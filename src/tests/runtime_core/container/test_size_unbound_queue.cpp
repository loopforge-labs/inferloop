// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <vector>

#include <gtest/gtest.h>

#include "runtime_core/allocator.h"
#include "runtime_core/container/size_unbound_queue.h"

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

TEST(SizeUnboundQueueTest, SizeTracksPushPopEraseAndClear)
{
    runtime::SizeUnboundQueue<QueueNode> queue;
    QueueNode first(1);
    QueueNode second(2);
    QueueNode third(3);

    EXPECT_TRUE(queue.isEmpty());
    EXPECT_EQ(queue.Size(), 0U);

    queue.PushBack(&first);
    queue.PushFront(&second);
    queue.PushBack(&third);

    EXPECT_EQ(queue.Size(), 3U);
    EXPECT_EQ(queue.Front(), &second);
    EXPECT_EQ(queue.Back(), &third);
    EXPECT_EQ(runtime::SizeUnboundQueue<QueueNode>::Next(&second), &first);

    EXPECT_EQ(queue.Erase(&first), 0);
    EXPECT_EQ(queue.Size(), 2U);
    EXPECT_EQ(queue.PopFront(), &second);
    EXPECT_EQ(queue.Size(), 1U);
    EXPECT_EQ(queue.PopBack(), &third);
    EXPECT_EQ(queue.Size(), 0U);
    EXPECT_TRUE(queue.isEmpty());
}

TEST(SizeUnboundQueueTest, EqualityReflectsCountAndUnderlyingSequence)
{
    runtime::SizeUnboundQueue<QueueNode> first;
    runtime::SizeUnboundQueue<QueueNode> second;

    auto* a1 = RUNTIME_CORE_ALLOCATE(QueueNode, 7);
    auto* a2 = RUNTIME_CORE_ALLOCATE(QueueNode, 8);
    auto* b1 = RUNTIME_CORE_ALLOCATE(QueueNode, 7);
    auto* b2 = RUNTIME_CORE_ALLOCATE(QueueNode, 8);

    ASSERT_NE(a1, nullptr);
    ASSERT_NE(a2, nullptr);
    ASSERT_NE(b1, nullptr);
    ASSERT_NE(b2, nullptr);

    first.PushBack(a1);
    first.PushBack(a2);
    second.PushBack(b1);
    second.PushBack(b2);

    EXPECT_TRUE(first == second);

    EXPECT_EQ(second.PopBack(), b2);
    RUNTIME_CORE_DEALLOCATE(b2);
    EXPECT_FALSE(first == second);
    EXPECT_TRUE(first != second);

    first.Clear();
    second.Clear();
}
