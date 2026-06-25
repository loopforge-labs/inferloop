// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstring>
#include <string>
#include <sys/socket.h>
#include <unistd.h>

#include <gtest/gtest.h>

#include "runtime_core/reactor/socket_reactor_handler.h"

namespace
{
    struct FakeBaseHandler : public runtime::ReactorHandler
    {
        FakeBaseHandler(int value, runtime::socket::handle_type handle) noexcept
            : runtime::ReactorHandler(handle)
            , forwardedValue(value)
        {
        }

        ~FakeBaseHandler() noexcept override = default;

        int forwardedValue{0};
    };

    class TestSocketHandler final : public runtime::SocketReactorHandler<FakeBaseHandler>
    {
    public:
        using runtime::SocketReactorHandler<FakeBaseHandler>::SocketReactorHandler;

        ~TestSocketHandler() noexcept override
        {
            this->setHandle(RUNTIME_CORE_INVALID_HANDLE);
        }

        runtime::socket::s_size_t Read(char* buf, std::size_t len) const noexcept
        {
            return this->ReadMsg(buf, len);
        }

        runtime::socket::s_size_t Send(const char* buf, std::size_t len) const noexcept
        {
            return this->SendMsg(buf, len);
        }
    };

    void CloseFdIfValid(const int fd) noexcept
    {
        if (fd != RUNTIME_CORE_INVALID_HANDLE)
        {
            (void)::close(fd);
        }
    }
}

TEST(SocketReactorHandlerTest, ConstructorForwardsArgumentsToBaseHandler)
{
    TestSocketHandler handler(7, 123);
    EXPECT_EQ(handler.forwardedValue, 7);
    EXPECT_EQ(handler.getHandle(), 123);
}

TEST(SocketReactorHandlerTest, SendAndReadUseUnderlyingNativeHandle)
{
    int sockets[2] = {RUNTIME_CORE_INVALID_HANDLE, RUNTIME_CORE_INVALID_HANDLE};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM, 0, sockets), 0);

    TestSocketHandler handler(5, sockets[0]);

    constexpr char outbound[] = "ping";
    ASSERT_EQ(handler.Send(outbound, sizeof(outbound) - 1U),
              static_cast<runtime::socket::s_size_t>(sizeof(outbound) - 1U));

    char peerBuffer[16] = {};
    ASSERT_EQ(::read(sockets[1], peerBuffer, sizeof(peerBuffer)),
              static_cast<ssize_t>(sizeof(outbound) - 1U));
    EXPECT_STREQ(peerBuffer, "ping");

    constexpr char inbound[] = "pong";
    ASSERT_EQ(::write(sockets[1], inbound, sizeof(inbound) - 1U),
              static_cast<ssize_t>(sizeof(inbound) - 1U));

    char handlerBuffer[16] = {};
    ASSERT_EQ(handler.Read(handlerBuffer, sizeof(handlerBuffer)),
              static_cast<runtime::socket::s_size_t>(sizeof(inbound) - 1U));
    EXPECT_STREQ(handlerBuffer, "pong");

    handler.closeHandle();
    CloseFdIfValid(sockets[1]);
}

TEST(SocketReactorHandlerTest, InvalidHandlesAndBadBuffersReturnSocketErrors)
{
    TestSocketHandler handler(0, RUNTIME_CORE_INVALID_HANDLE);
    char buffer[8] = {};

    EXPECT_EQ(handler.Read(buffer, sizeof(buffer)), runtime::socket::NET_IO_ERROR);
    EXPECT_EQ(handler.Read(nullptr, sizeof(buffer)), runtime::socket::NET_IO_ERROR);
    EXPECT_EQ(handler.Send("x", 1U), runtime::socket::NET_IO_ERROR);
    EXPECT_EQ(handler.Send(nullptr, 1U), runtime::socket::NET_IO_ERROR);
    EXPECT_EQ(handler.Send(nullptr, 0U), runtime::socket::NET_IO_ERROR);
}

TEST(SocketReactorHandlerTest, ZeroLengthSendWithValidHandleSucceeds)
{
    int sockets[2] = {RUNTIME_CORE_INVALID_HANDLE, RUNTIME_CORE_INVALID_HANDLE};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM, 0, sockets), 0);

    TestSocketHandler handler(1, sockets[0]);
    EXPECT_EQ(handler.Send(nullptr, 0U), 0);

    handler.closeHandle();
    CloseFdIfValid(sockets[1]);
}
