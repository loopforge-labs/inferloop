// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <array>
#include <list>
#include <sys/socket.h>
#include <unistd.h>

#include <gtest/gtest.h>

#include "runtime_core/message_encoding/serialization_codec.h"
#include "runtime_core/os/os_def.h"
#include "runtime_core/system_messages.h"

TEST(SystemMessagesTest, MessageTypeConstantsMatchRuntimeEnumValues)
{
    EXPECT_EQ(runtime::StopServiceMessage::MSG_TYPE, static_cast<std::uint16_t>(runtime::MSG_TYPE::kServiceStop));
    EXPECT_EQ(runtime::ExitServiceMessage::MSG_TYPE, static_cast<std::uint16_t>(runtime::MSG_TYPE::kServiceExit));
    EXPECT_EQ(runtime::DispatchInfoChangedNotification::MSG_TYPE, static_cast<std::uint16_t>(runtime::MSG_TYPE::kDispatcherInfoChange));
    EXPECT_EQ(runtime::GarbageReclaimMessage::MSG_TYPE, static_cast<std::uint16_t>(runtime::MSG_TYPE::kGarbageReclaim));
    EXPECT_EQ(runtime::AcceptProtocolRequestMessage::MSG_TYPE, static_cast<std::uint16_t>(runtime::MSG_TYPE::kAcceptControlRequest));
}

TEST(SystemMessagesTest, SimpleSystemMessagesRoundTripThroughCodec)
{
    runtime::StopServiceMessage stop;
    stop.m_sysID = 101U;
    char* stopBuf = nullptr;
    std::size_t stopLen = 0;
    ASSERT_EQ(runtime::encodeMessage(stop, stopBuf, stopLen), 0);
    runtime::StopServiceMessage decodedStop;
    ASSERT_EQ(runtime::decodeStrictMessage(decodedStop, stopBuf, stopLen), 0);
    EXPECT_EQ(decodedStop.m_sysID, stop.m_sysID);

    runtime::ExitServiceMessage exit;
    exit.m_sysID = 202U;
    char* exitBuf = nullptr;
    std::size_t exitLen = 0;
    ASSERT_EQ(runtime::encodeMessage(exit, exitBuf, exitLen), 0);
    runtime::ExitServiceMessage decodedExit;
    ASSERT_EQ(runtime::decodeStrictMessage(decodedExit, exitBuf, exitLen), 0);
    EXPECT_EQ(decodedExit.m_sysID, exit.m_sysID);

    runtime::DispatchInfoChangedNotification changed;
    changed.m_dummy = 303U;
    char* changedBuf = nullptr;
    std::size_t changedLen = 0;
    ASSERT_EQ(runtime::encodeMessage(changed, changedBuf, changedLen), 0);
    runtime::DispatchInfoChangedNotification decodedChanged;
    ASSERT_EQ(runtime::decodeStrictMessage(decodedChanged, changedBuf, changedLen), 0);
    EXPECT_EQ(decodedChanged.m_dummy, changed.m_dummy);

    runtime::GarbageReclaimMessage garbage;
    garbage.m_dummy = 404U;
    char* garbageBuf = nullptr;
    std::size_t garbageLen = 0;
    ASSERT_EQ(runtime::encodeMessage(garbage, garbageBuf, garbageLen), 0);
    runtime::GarbageReclaimMessage decodedGarbage;
    ASSERT_EQ(runtime::decodeStrictMessage(decodedGarbage, garbageBuf, garbageLen), 0);
    EXPECT_EQ(decodedGarbage.m_dummy, garbage.m_dummy);
}

TEST(SystemMessagesTest, ForwardDispatchInfoChangeItemRoundTripsTaskTypeAndList)
{
    runtime::ForwardDispatchInfoChangeItem item;
    item.m_taskType = 7U;
    item.m_msgTypeList = {11U, 22U, 33U};

    char* buffer = nullptr;
    std::size_t bufferLen = 0;
    ASSERT_EQ(runtime::encodeMessage(item, buffer, bufferLen), 0);

    runtime::ForwardDispatchInfoChangeItem decoded;
    ASSERT_EQ(runtime::decodeStrictMessage(decoded, buffer, bufferLen), 0);
    EXPECT_EQ(decoded.m_taskType, item.m_taskType);
    EXPECT_EQ(decoded.m_msgTypeList, item.m_msgTypeList);
}

TEST(SystemMessagesTest, AcceptProtocolRequestMessageDefaultsAndSocketOwnershipBehave)
{
    runtime::AcceptProtocolRequestMessage message;
    EXPECT_FALSE(message.hasValidHandle());
    EXPECT_EQ(message.getHandle(), RUNTIME_CORE_INVALID_HANDLE);
    EXPECT_EQ(message.releaseSocket(), RUNTIME_CORE_INVALID_HANDLE);

    int sockets[2] = {-1, -1};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM, 0, sockets), 0);

    message.adoptSocket(sockets[0]);
    EXPECT_TRUE(message.hasValidHandle());
    EXPECT_EQ(message.getHandle(), sockets[0]);

    const int released = message.releaseHandle();
    EXPECT_EQ(released, sockets[0]);
    EXPECT_FALSE(message.hasValidHandle());
    EXPECT_EQ(message.getHandle(), RUNTIME_CORE_INVALID_HANDLE);

    ::close(released);
    ::close(sockets[1]);
}

TEST(SystemMessagesTest, AcceptProtocolRequestMessageRoundTripsListAndHandleValue)
{
    runtime::AcceptProtocolRequestMessage message;
    message.m_handle = 42;

    runtime::ForwardDispatchInfoChangeItem item;
    item.m_taskType = 9U;
    item.m_msgTypeList = {1U, 5U, 9U};
    message.m_itemList.push_back(item);

    char* buffer = nullptr;
    std::size_t bufferLen = 0;
    ASSERT_EQ(runtime::encodeMessage(message, buffer, bufferLen), 0);

    runtime::AcceptProtocolRequestMessage decoded;
    ASSERT_EQ(runtime::decodeStrictMessage(decoded, buffer, bufferLen), 0);
    EXPECT_EQ(decoded.m_handle, 42);
    ASSERT_EQ(decoded.m_itemList.size(), 1U);
    EXPECT_EQ(decoded.m_itemList.front().m_taskType, 9U);
    EXPECT_EQ(decoded.m_itemList.front().m_msgTypeList, std::list<std::uint16_t>({1U, 5U, 9U}));

    decoded.m_handle = RUNTIME_CORE_INVALID_HANDLE;
}
