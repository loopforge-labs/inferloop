// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>
#include <chrono>
#include <thread>

#include <gtest/gtest.h>

#include "runtime_core/task_interface.h"

namespace
{
    struct SimpleTaskPayload
    {
        static constexpr std::uint16_t MSG_TYPE = 701U;

        void getSerializedSize(std::size_t& size) noexcept
        {
            runtime::getSerializedSize(size, value);
        }

        template <typename ENCODER>
        void encodeValue(char*& buffer) noexcept
        {
            runtime::encodeValue<ENCODER>(buffer, value);
        }

        template <typename DECODER>
        std::int32_t decodeValue(runtime::DecodeContext& context) noexcept
        {
            return runtime::decodeValue<DECODER>(value, context) ? -1 : 0;
        }

        template <typename DECODER>
        std::int32_t destroyValue(runtime::DecodeContext& context) noexcept
        {
            return runtime::destroyValue<DECODER>(value, context) ? -1 : 0;
        }

        std::uint32_t value{0};
        std::uint32_t m_sysID{0};
    };

    class FakeTaskInterface final : public runtime::TaskInterface
    {
    public:
        ~FakeTaskInterface() noexcept override
        {
            runtime::deleteMessage(lastMessage);
        }

        std::int32_t Init() noexcept override
        {
            return 0;
        }

        runtime::RES_TYPE Exit([[maybe_unused]] runtime::EXIT_TASK_PARAM param) noexcept override
        {
            return runtime::RES_TYPE::kTaskType;
        }

        std::int32_t PostMsg(runtime::Message* message) noexcept override
        {
            ++postCalls;
            runtime::deleteMessage(lastMessage);
            lastMessage = nullptr;

            if (postResult != 0)
            {
                return postResult;
            }

            lastMessage = runtime::cloneMessage(message);
            if (autoSignal)
            {
                const std::uint32_t syncId = message->getSyncMsgID();
                if (asyncSignal)
                {
                    std::thread([syncId, processed = processedFlag]() {
                        std::this_thread::sleep_for(std::chrono::milliseconds(10));
                        runtime::SyncMessageRegistry::Instance().Signal(syncId, processed);
                    }).detach();
                }
                else
                {
                    runtime::SyncMessageRegistry::Instance().Signal(syncId, processedFlag);
                }
            }
            return 0;
        }

        runtime::Message* lastMessage{nullptr};
        std::int32_t postResult{0};
        std::int32_t postCalls{0};
        bool autoSignal{false};
        bool asyncSignal{false};
        bool processedFlag{true};
    };
}

TEST(TaskInterfaceTest, TypeAndIdSettersExposeCurrentIdentity)
{
    FakeTaskInterface task;

    EXPECT_EQ(task.getTaskType(), runtime::kInvalidType);
    EXPECT_EQ(task.getTaskID(), runtime::kInvalidId);

    task.setTaskType(17U);
    task.setTaskID(23U);

    EXPECT_EQ(task.getTaskType(), 17U);
    EXPECT_EQ(task.getTaskID(), 23U);
}

TEST(TaskInterfaceTest, PostTaskMsgEncodesPayloadAndClearsServicePointer)
{
    FakeTaskInterface task;
    SimpleTaskPayload payload;
    payload.value = 123456U;

    ASSERT_EQ(task.PostTaskMsg(payload), 0);
    ASSERT_NE(task.lastMessage, nullptr);
    EXPECT_EQ(task.lastMessage->getMsgType(), SimpleTaskPayload::MSG_TYPE);
    EXPECT_EQ(task.lastMessage->m_service, nullptr);

    SimpleTaskPayload decoded;
    ASSERT_EQ(runtime::decodeMessage(decoded, task.lastMessage), 0);
    EXPECT_EQ(decoded.value, payload.value);
}

TEST(TaskInterfaceTest, PostTaskMsgFailurePropagatesErrorWithoutRetainingMessage)
{
    FakeTaskInterface task;
    task.postResult = -1;

    SimpleTaskPayload payload;
    payload.value = 7U;

    EXPECT_EQ(task.PostTaskMsg(payload), -1);
    EXPECT_EQ(task.postCalls, 1);
    EXPECT_EQ(task.lastMessage, nullptr);
}

TEST(TaskInterfaceTest, PostTaskSysMsgReturnsSuccessWhenReceiverSignalsProcessed)
{
    FakeTaskInterface task;
    task.autoSignal = true;
    task.processedFlag = true;

    SimpleTaskPayload payload;
    payload.value = 88U;

    EXPECT_EQ(task.PostTaskSysMsg(payload), 0);
    ASSERT_NE(task.lastMessage, nullptr);
    EXPECT_NE(payload.m_sysID, 0U);
    EXPECT_EQ(task.lastMessage->getSyncMsgID(), payload.m_sysID);
}

TEST(TaskInterfaceTest, PostTaskSysMsgFailsWhenReceiverMarksMessageUnprocessed)
{
    FakeTaskInterface task;
    task.autoSignal = true;
    task.processedFlag = false;
    task.asyncSignal = true;

    SimpleTaskPayload payload;
    payload.value = 99U;

    EXPECT_EQ(task.PostTaskSysMsg(payload), -1);
    EXPECT_NE(payload.m_sysID, 0U);
}

TEST(TaskInterfaceTest, PostTaskSysMsgFailsWhenPostingItselfFails)
{
    FakeTaskInterface task;
    task.postResult = -1;

    SimpleTaskPayload payload;
    payload.value = 101U;

    EXPECT_EQ(task.PostTaskSysMsg(payload), -1);
    EXPECT_NE(payload.m_sysID, 0U);
    EXPECT_EQ(task.lastMessage, nullptr);
}
