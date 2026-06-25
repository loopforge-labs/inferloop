// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <array>
#include <cstddef>
#include <cstring>
#include <memory>

#include <gtest/gtest.h>

#include "runtime_core/comm_def.h"
#include "runtime_core/message.h"

namespace
{
    struct MessageDeleter
    {
        void operator()(runtime::Message* message) const noexcept
        {
            runtime::deleteMessage(message);
        }
    };

    using MessagePtr = std::unique_ptr<runtime::Message, MessageDeleter>;

    MessagePtr MakeMessage(std::size_t bodySize, std::uint16_t messageType = runtime::kInvalidType)
    {
        return MessagePtr(runtime::newMessage(bodySize, messageType));
    }
}

TEST(MessageTest, CalcSizeAndAllocationExposeExpectedHeaderAndBodyLayout)
{
    static_assert(runtime::Message::K_MSG_HEAD_SIZE ==
        static_cast<std::int32_t>(sizeof(std::uint16_t) + sizeof(std::uint16_t) + sizeof(std::uint32_t) + sizeof(std::uint32_t)));

    const std::size_t bodySize = 16U;
    MessagePtr message = MakeMessage(bodySize, 0x1234U);
    ASSERT_NE(message, nullptr);

    EXPECT_EQ(runtime::Message::calcMessageSize(bodySize), sizeof(runtime::Message) + bodySize);
    EXPECT_EQ(message->getMsgBodyLen(), bodySize);
    EXPECT_EQ(message->getMsgLen(), bodySize + runtime::Message::K_MSG_HEAD_SIZE);
    EXPECT_EQ(message->getMsgType(), 0x1234U);
    EXPECT_EQ(message->getSyncMsgID(), 0U);
    EXPECT_EQ(message->m_next, nullptr);
    EXPECT_EQ(message->m_service, nullptr);

    char* const bodyPtr = message->getMsgBodyPtr();
    EXPECT_NE(bodyPtr, nullptr);
    EXPECT_EQ(message->getMsgPtr(), bodyPtr - runtime::Message::K_MSG_HEAD_SIZE);
}

TEST(MessageTest, BodyTypeSyncAndAddressSettersUpdateOnlyTheirTargetState)
{
    MessagePtr message = MakeMessage(8U, 0x0055U);
    ASSERT_NE(message, nullptr);

    message->setMsgBodyLen(6U);
    message->setMsgType(0x0066U);
    message->setSyncMsgID(0x12345678U);
    message->setSrcNodeType(11U);
    message->setSrcNodeID(22U);
    message->setSrcServiceType(33U);
    message->setSrcServiceID(44U);
    message->setDesServiceType(55U);
    message->setDesServiceID(66U);

    EXPECT_EQ(message->getMsgBodyLen(), 6U);
    EXPECT_EQ(message->getMsgType(), 0x0066U);
    EXPECT_EQ(message->getSyncMsgID(), 0x12345678U);
    EXPECT_EQ(message->getSrcNodeType(), 11U);
    EXPECT_EQ(message->getSrcNodeID(), 22U);
    EXPECT_EQ(message->getSrcServiceType(), 33U);
    EXPECT_EQ(message->getSrcServiceID(), 44U);
    EXPECT_EQ(message->getDesServiceType(), 55U);
    EXPECT_EQ(message->getDesServiceID(), 66U);

    const runtime::MessageAddress srcAddr(7U, 8U, 9U, 10U);
    message->setSrcMsgAddr(srcAddr);
    EXPECT_EQ(message->getSrcMsgAddr(), srcAddr);
    EXPECT_EQ(message->getSrcNodeType(), 7U);
    EXPECT_EQ(message->getSrcNodeID(), 8U);
    EXPECT_EQ(message->getSrcServiceType(), 9U);
    EXPECT_EQ(message->getSrcServiceID(), 10U);
    EXPECT_EQ(message->getDesServiceType(), 55U);
    EXPECT_EQ(message->getDesServiceID(), 66U);
}

TEST(MessageTest, CloneMessageCopiesHeaderStateAndBodyBytesIndependently)
{
    MessagePtr message = MakeMessage(6U, 0x0099U);
    ASSERT_NE(message, nullptr);

    message->setSyncMsgID(0x13572468U);
    message->setSrcMsgAddr(runtime::MessageAddress(1U, 2U, 3U, 4U));
    message->setDesServiceType(12U);
    message->setDesServiceID(34U);

    const std::array<char, 6> payload = {'i', 'n', 'f', 'e', 'r', '\0'};
    std::memcpy(message->getMsgBodyPtr(), payload.data(), payload.size());

    MessagePtr cloned(runtime::cloneMessage(message.get()));
    ASSERT_NE(cloned, nullptr);

    EXPECT_EQ(cloned->getMsgBodyLen(), message->getMsgBodyLen());
    EXPECT_EQ(cloned->getMsgType(), message->getMsgType());
    EXPECT_EQ(cloned->getSyncMsgID(), message->getSyncMsgID());
    EXPECT_EQ(cloned->getSrcMsgAddr(), message->getSrcMsgAddr());
    EXPECT_EQ(cloned->getDesServiceType(), message->getDesServiceType());
    EXPECT_EQ(cloned->getDesServiceID(), message->getDesServiceID());
    EXPECT_EQ(std::memcmp(cloned->getMsgBodyPtr(), message->getMsgBodyPtr(), payload.size()), 0);

    cloned->getMsgBodyPtr()[0] = 'X';
    EXPECT_EQ(message->getMsgBodyPtr()[0], 'i');
    EXPECT_EQ(cloned->getMsgBodyPtr()[0], 'X');
}

TEST(MessageTest, NullCloneAndDeleteAreSafe)
{
    EXPECT_EQ(runtime::cloneMessage(nullptr), nullptr);
    runtime::deleteMessage(nullptr);
    SUCCEED();
}
