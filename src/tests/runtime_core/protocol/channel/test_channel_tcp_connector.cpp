// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <gtest/gtest.h>

#include "runtime_core/protocol/channel/channel_tcp_connector.h"

namespace
{
    class FakeTransportBase
    {
    public:
        template <typename SERVICE_TYPE>
        explicit FakeTransportBase(SERVICE_TYPE&) noexcept
        {
        }

        virtual ~FakeTransportBase() noexcept = default;

        virtual void Close() noexcept
        {
        }

        virtual std::int32_t Connect(const char*, std::uint16_t, std::uint32_t) noexcept
        {
            return 0;
        }

        virtual void setTcpKeepAlive(runtime::socket::SocketView) noexcept
        {
        }

        virtual std::int32_t setTimer(runtime::TimerHandler*, std::uint32_t, std::uint32_t) noexcept
        {
            return 0;
        }

        virtual void CancelTimer(runtime::TimerHandler*) noexcept
        {
        }

    protected:
        virtual void OnConnectSucceeded(runtime::socket::handle_type) noexcept
        {
        }

        virtual void OnConnectSucceededSocket(runtime::socket::handle_type) noexcept
        {
        }

        virtual void OnConnectFailed() noexcept
        {
        }
    };

    struct FakeConnectorService
    {
        using TcpConnector = FakeTransportBase;

        void OnConnectSucceed(runtime::ProtocolChannelConnectorBase*, runtime::socket::handle_type) noexcept
        {
        }

        void OnConnectFailed(runtime::ProtocolChannelConnectorBase*) noexcept
        {
        }

        std::int32_t setTimer(runtime::TimerHandler*, std::uint32_t, std::uint32_t) noexcept
        {
            return 0;
        }

        void CancelTimer(runtime::TimerHandler*) noexcept
        {
        }
    };
}

TEST(ChannelTcpConnectorTest, ReusesUnifiedImplementation)
{
    FakeConnectorService service;
    runtime::IpAddress remote("10.3.3.9", 9500U);
    runtime::IpAddress local("127.0.0.1", 9600U);

    runtime::ChannelTcpConnector<FakeConnectorService> connector(service, 88U, remote, local, runtime::PROT_TYPE::kTcp);

    EXPECT_EQ(connector.getHandleID(), 88U);
    EXPECT_EQ(connector.getRemoteAddr(), remote);
    EXPECT_EQ(connector.getLocalAddr(), local);
    EXPECT_EQ(connector.getProtType(), runtime::PROT_TYPE::kTcp);
}
