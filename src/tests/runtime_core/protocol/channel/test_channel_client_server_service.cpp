// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <algorithm>
#include <cstring>
#include <list>
#include <memory>
#include <sys/socket.h>
#include <unistd.h>

#include <gtest/gtest.h>

#include "runtime_core/message.h"
#include "runtime_core/outbound_message.h"
#include "runtime_core/protocol/channel/channel_client_server_service.h"
#include "runtime_core/system_messages.h"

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

    class TestChannelClientServerService final : public runtime::ChannelClientServerService
    {
    public:
        using runtime::ChannelClientServerService::OnChannelAcceptSocket;
        using runtime::ChannelClientServerService::getSubMsgTypeList;
        using runtime::ChannelClientServerService::onMessage;
        using runtime::ChannelClientServerService::processMessage;

        ChannelHandler* AllocateChannelServiceHandler() noexcept override
        {
            return nullptr;
        }

        void OnChannelAccept(const runtime::socket::handle_type handle) noexcept override
        {
            ++acceptCalls;
            lastAcceptedHandle = handle;
        }

        int acceptCalls{0};
        runtime::socket::handle_type lastAcceptedHandle{RUNTIME_CORE_INVALID_HANDLE};
    };

    void CloseFdIfValid(const int fd) noexcept
    {
        if (fd != RUNTIME_CORE_INVALID_HANDLE)
        {
            (void)::close(fd);
        }
    }
} // namespace

TEST(ChannelClientServerServiceTest, OnChannelAcceptSocketForwardsToAcceptCallback)
{
    TestChannelClientServerService service;

    service.OnChannelAcceptSocket(37);

    EXPECT_EQ(service.acceptCalls, 1);
    EXPECT_EQ(service.lastAcceptedHandle, 37);
}

TEST(ChannelClientServerServiceTest, OnMessageTransfersSocketOwnershipToAcceptCallback)
{
    int sockets[2] = {RUNTIME_CORE_INVALID_HANDLE, RUNTIME_CORE_INVALID_HANDLE};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM, 0, sockets), 0);

    TestChannelClientServerService service;
    runtime::AcceptProtocolRequestMessage message;
    message.adoptSocket(sockets[0]);

    service.onMessage(message, runtime::MessageAddress());

    EXPECT_EQ(service.acceptCalls, 1);
    EXPECT_EQ(service.lastAcceptedHandle, sockets[0]);
    EXPECT_FALSE(message.hasValidHandle());
    EXPECT_EQ(message.getHandle(), RUNTIME_CORE_INVALID_HANDLE);

    CloseFdIfValid(service.lastAcceptedHandle);
    CloseFdIfValid(sockets[1]);
}

TEST(ChannelClientServerServiceTest, ProcessMessageDecodesAcceptRequestAndDispatchesAcceptedHandle)
{
    int sockets[2] = {RUNTIME_CORE_INVALID_HANDLE, RUNTIME_CORE_INVALID_HANDLE};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM, 0, sockets), 0);

    TestChannelClientServerService service;
    runtime::AcceptProtocolRequestMessage payload;
    payload.adoptSocket(sockets[0]);

    MessagePtr message(runtime::prepareMessage(payload));
    ASSERT_NE(message, nullptr);

    service.processMessage(message.get());

    EXPECT_EQ(service.acceptCalls, 1);
    EXPECT_EQ(service.lastAcceptedHandle, sockets[0]);

    CloseFdIfValid(service.lastAcceptedHandle);
    CloseFdIfValid(sockets[1]);
}

TEST(ChannelClientServerServiceTest, ProcessMessageRejectsMalformedAcceptRequestWithoutDispatch)
{
    TestChannelClientServerService service;
    MessagePtr malformed(runtime::newMessage(0U, runtime::AcceptProtocolRequestMessage::MSG_TYPE));
    ASSERT_NE(malformed, nullptr);

    service.processMessage(malformed.get());

    EXPECT_EQ(service.acceptCalls, 0);
    EXPECT_EQ(service.lastAcceptedHandle, RUNTIME_CORE_INVALID_HANDLE);
}

TEST(ChannelClientServerServiceTest, SubscriptionListIncludesAcceptProtocolRequestType)
{
    TestChannelClientServerService service;
    std::list<std::uint16_t> msgTypes;

    service.getSubMsgTypeList(msgTypes);

    const auto it = std::find(msgTypes.begin(), msgTypes.end(), runtime::AcceptProtocolRequestMessage::MSG_TYPE);
    EXPECT_NE(it, msgTypes.end());
}
