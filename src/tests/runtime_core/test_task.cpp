// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>

#include <gtest/gtest.h>

#define private public
#include "runtime_core/task.h"
#undef private

namespace
{
    class InspectableTask final : public runtime::Task
    {
    public:
        std::int32_t PostMsg(runtime::Message* message) noexcept override
        {
            ++postCalls;
            lastPostedType = message == nullptr ? 0U : message->getMsgType();

            if (signalSync && message != nullptr)
            {
                runtime::SyncMessageRegistry::Instance().Signal(message->getSyncMsgID(), processedFlag);
            }

            return postResult;
        }

        void OnRun() noexcept override
        {
        }

        bool keepRunning() const noexcept
        {
            return this->isKeepRunning();
        }

        using runtime::Task::Allocate;
        using runtime::Task::Deallocate;
        using runtime::Task::Free;
        using runtime::Task::Malloc;
        using runtime::Task::processMessage;

        std::int32_t postResult{0};
        std::int32_t postCalls{0};
        bool signalSync{false};
        bool processedFlag{true};
        std::uint16_t lastPostedType{0};
    };

    struct DummyObject
    {
        explicit DummyObject(int v) noexcept
            : value(v)
        {
        }

        int value{0};
    };
}

TEST(TaskTest, DefaultLoopStateAndAllocationHelpersBehaveNormally)
{
    InspectableTask task;

    EXPECT_TRUE(task.keepRunning());

    void* buffer = task.Malloc(64U);
    ASSERT_NE(buffer, nullptr);
    task.Free(buffer, 64U);

    DummyObject* object = task.Allocate<DummyObject>(42);
    ASSERT_NE(object, nullptr);
    EXPECT_EQ(object->value, 42);
    task.Deallocate(object);
}

TEST(TaskTest, ProcessStopMessageSignalsSyncRegistry)
{
    InspectableTask task;
    runtime::SyncMessageRegistry::SyncMessageContext context;
    const std::uint32_t msgId = runtime::SyncMessageRegistry::Instance().RegSyncMsg(context);
    ASSERT_NE(msgId, 0U);

    runtime::StopServiceMessage stop;
    stop.m_sysID = msgId;
    runtime::Message* message = runtime::prepareMessage(stop);
    ASSERT_NE(message, nullptr);

    task.processMessage(message);

    EXPECT_TRUE(context.isProcessed());

    runtime::SyncMessageRegistry::Instance().UnregisterSyncMsg(msgId);
    runtime::deleteMessage(message);
}

TEST(TaskTest, ProcessExitAndOtherMessagesOnlyChangeLoopStateForExit)
{
    InspectableTask exitTask;
    runtime::ExitServiceMessage exitMessageValue;
    runtime::Message* exitMessage = runtime::prepareMessage(exitMessageValue);
    ASSERT_NE(exitMessage, nullptr);

    exitTask.processMessage(exitMessage);
    EXPECT_FALSE(exitTask.keepRunning());
    runtime::deleteMessage(exitMessage);

    InspectableTask otherTask;
    runtime::GarbageReclaimMessage reclaim;
    runtime::Message* reclaimMessage = runtime::prepareMessage(reclaim);
    ASSERT_NE(reclaimMessage, nullptr);
    otherTask.processMessage(reclaimMessage);
    EXPECT_TRUE(otherTask.keepRunning());
    runtime::deleteMessage(reclaimMessage);

    runtime::Message* unknown = runtime::newMessage(0U);
    ASSERT_NE(unknown, nullptr);
    unknown->setMsgType(65535U);
    otherTask.processMessage(unknown);
    EXPECT_TRUE(otherTask.keepRunning());
    runtime::deleteMessage(unknown);
}

TEST(TaskTest, ExitStopTaskUsesSynchronousPostingPath)
{
    InspectableTask task;
    task.signalSync = true;
    task.processedFlag = true;

    EXPECT_EQ(task.Exit(runtime::EXIT_TASK_PARAM::kStopTask), runtime::RES_TYPE::kTaskType);
    EXPECT_EQ(task.postCalls, 1);
    EXPECT_EQ(task.lastPostedType, runtime::StopServiceMessage::MSG_TYPE);
    EXPECT_TRUE(task.keepRunning());
}

TEST(TaskTest, ExitStopTaskOnWorkerThreadStopsLoopWithoutPosting)
{
    InspectableTask task;
    task.m_hThread = runtime::ThreadManager::ThreadHandle(runtime::socket::ThreadSelf());

    EXPECT_EQ(task.Exit(runtime::EXIT_TASK_PARAM::kStopTask), runtime::RES_TYPE::kTaskType);
    EXPECT_EQ(task.postCalls, 0);
    EXPECT_FALSE(task.keepRunning());

    task.m_hThread.getRef() = INVALID_THREAD_HANDLE;
}

TEST(TaskTest, ExitTaskFallsBackToStoppingLoopWhenPostFails)
{
    InspectableTask task;
    task.postResult = -1;

    EXPECT_EQ(task.Exit(runtime::EXIT_TASK_PARAM::kExitTask), runtime::RES_TYPE::kTaskType);
    EXPECT_EQ(task.postCalls, 1);
    EXPECT_EQ(task.lastPostedType, runtime::ExitServiceMessage::MSG_TYPE);
    EXPECT_FALSE(task.keepRunning());
}
