// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>
#include <vector>

#include <gtest/gtest.h>

#include "runtime_core/dispatcher/type_task.h"
#include "runtime_core/system_messages.h"

namespace {
class FakeBucketTask final : public runtime::TaskInterface {
public:
    ~FakeBucketTask() noexcept override {
        for (auto* message : receivedMessages) {
            runtime::deleteMessage(message);
        }
    }

    std::int32_t Init() noexcept override { return 0; }

    runtime::RES_TYPE Exit([[maybe_unused]] runtime::EXIT_TASK_PARAM param) noexcept override {
        return runtime::RES_TYPE::kTaskType;
    }

    std::int32_t PostMsg(runtime::Message* message) noexcept override {
        ++postCalls;
        if (postResult != 0) {
            return postResult;
        }

        receivedMessages.push_back(runtime::cloneMessage(message));
        return 0;
    }

    std::vector<runtime::Message*> receivedMessages;
    std::int32_t postCalls{0};
    std::int32_t postResult{0};
};
} // namespace

TEST(TaskBucketBaseTest, InsertEraseAndSnapshotBehaveAsExpected) {
    runtime::TaskBucketBase bucket;
    FakeBucketTask first;
    FakeBucketTask second;
    first.setTaskType(11U);
    first.setTaskID(101U);
    second.setTaskType(11U);
    second.setTaskID(202U);

    EXPECT_EQ(bucket.InsertTask(nullptr), -1);
    EXPECT_EQ(bucket.InsertTask(&first), 0);
    EXPECT_EQ(bucket.InsertTask(&first), -1);
    EXPECT_EQ(bucket.InsertTask(&second), 0);
    EXPECT_FALSE(bucket.isEmpty());

    std::vector<runtime::TaskInterface*> snapshot;
    bucket.getTaskList(snapshot);
    ASSERT_EQ(snapshot.size(), 2U);
    EXPECT_EQ(snapshot[0], &first);
    EXPECT_EQ(snapshot[1], &second);

    EXPECT_EQ(bucket.EraseTask(101U), 0);
    EXPECT_EQ(bucket.EraseTask(runtime::TypeIdPair{11U, 202U}), 0);
    EXPECT_TRUE(bucket.isEmpty());
    EXPECT_EQ(bucket.EraseTask(202U), -1);
}

TEST(TaskBucketBaseTest, BroadcastClonesMessageForEachTargetAndConsumesOriginal) {
    runtime::TaskBucketBase bucket;
    FakeBucketTask first;
    FakeBucketTask second;
    first.setTaskType(21U);
    first.setTaskID(1U);
    second.setTaskType(21U);
    second.setTaskID(2U);
    ASSERT_EQ(bucket.InsertTask(&first), 0);
    ASSERT_EQ(bucket.InsertTask(&second), 0);

    runtime::StopServiceMessage stop;
    runtime::Message* original = runtime::prepareMessage(stop);
    ASSERT_NE(original, nullptr);
    const auto originalSyncId = original->getSyncMsgID();

    EXPECT_EQ(bucket.broadcastMessage(original), 0);
    ASSERT_EQ(first.receivedMessages.size(), 1U);
    ASSERT_EQ(second.receivedMessages.size(), 1U);
    EXPECT_NE(first.receivedMessages.front(), second.receivedMessages.front());
    EXPECT_EQ(first.receivedMessages.front()->getMsgType(), runtime::StopServiceMessage::MSG_TYPE);
    EXPECT_EQ(second.receivedMessages.front()->getMsgType(), runtime::StopServiceMessage::MSG_TYPE);
    EXPECT_EQ(first.receivedMessages.front()->getSyncMsgID(), originalSyncId);
}

TEST(TaskBucketBaseTest, BroadcastSkipsFailedTargetsAndRejectsNullMessage) {
    runtime::TaskBucketBase bucket;
    FakeBucketTask first;
    FakeBucketTask second;
    first.setTaskType(31U);
    first.setTaskID(1U);
    second.setTaskType(31U);
    second.setTaskID(2U);
    second.postResult = -1;
    ASSERT_EQ(bucket.InsertTask(&first), 0);
    ASSERT_EQ(bucket.InsertTask(&second), 0);

    EXPECT_EQ(bucket.broadcastMessage(nullptr), -1);

    runtime::GarbageReclaimMessage reclaim;
    runtime::Message* message = runtime::prepareMessage(reclaim);
    ASSERT_NE(message, nullptr);

    EXPECT_EQ(bucket.broadcastMessage(message), 0);
    ASSERT_EQ(first.receivedMessages.size(), 1U);
    EXPECT_TRUE(second.receivedMessages.empty());
    EXPECT_EQ(first.postCalls, 1);
    EXPECT_EQ(second.postCalls, 1);
}

TEST(TaskBucketTest, ThreadMutexVariantUsesRoundRobinSelection) {
    runtime::TaskBucket<runtime::ThreadMutex> bucket;
    FakeBucketTask first;
    FakeBucketTask second;
    first.setTaskType(41U);
    first.setTaskID(1U);
    second.setTaskType(41U);
    second.setTaskID(2U);
    ASSERT_EQ(bucket.InsertTask(&first), 0);
    ASSERT_EQ(bucket.InsertTask(&second), 0);

    EXPECT_EQ(bucket.getTask(), &first);
    EXPECT_EQ(bucket.getTask(), &second);
    EXPECT_EQ(bucket.getTask(), &first);
}

TEST(TaskBucketTest, RwThreadMutexVariantUsesRoundRobinSelection) {
    runtime::TaskBucket<runtime::RwThreadMutex> bucket;
    FakeBucketTask first;
    FakeBucketTask second;
    first.setTaskType(42U);
    first.setTaskID(1U);
    second.setTaskType(42U);
    second.setTaskID(2U);
    ASSERT_EQ(bucket.InsertTask(&first), 0);
    ASSERT_EQ(bucket.InsertTask(&second), 0);

    EXPECT_EQ(bucket.getTask(), &first);
    EXPECT_EQ(bucket.getTask(), &second);
    EXPECT_EQ(bucket.getTask(), &first);
}

TEST(TaskBucketTest, NullMutexVariantWrapsAroundWithoutAtomicState) {
    runtime::TaskBucket<runtime::RuntimeNullMutex> bucket;
    FakeBucketTask first;
    FakeBucketTask second;
    first.setTaskType(43U);
    first.setTaskID(1U);
    second.setTaskType(43U);
    second.setTaskID(2U);
    ASSERT_EQ(bucket.InsertTask(&first), 0);
    ASSERT_EQ(bucket.InsertTask(&second), 0);

    EXPECT_EQ(bucket.getTask(), &first);
    EXPECT_EQ(bucket.getTask(), &second);
    EXPECT_EQ(bucket.getTask(), &first);
}
