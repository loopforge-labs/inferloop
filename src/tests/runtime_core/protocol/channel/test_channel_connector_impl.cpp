// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>
#include <string>

#include <gtest/gtest.h>

#include "runtime_core/protocol/channel/channel_connector_impl.h"

namespace
{
    struct FakeConnectorService;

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
            ++closeCalls;
        }

        virtual std::int32_t Connect(const char* host, const std::uint16_t port, const std::uint32_t timeoutMs) noexcept
        {
            lastHost = host != nullptr ? host : "";
            lastPort = port;
            lastTimeoutMs = timeoutMs;
            return connectResult;
        }

        virtual void setTcpKeepAlive(runtime::socket::SocketView socket) noexcept
        {
            lastKeepAliveHandle = socket.getHandle();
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

    public:
        std::string lastHost;
        std::uint16_t lastPort{0U};
        std::uint32_t lastTimeoutMs{0U};
        runtime::socket::handle_type lastKeepAliveHandle{RUNTIME_CORE_INVALID_HANDLE};
        std::int32_t connectResult{0};
        int closeCalls{0};
    };

    struct FakeConnectorService
    {
        void OnConnectSucceed(runtime::ProtocolChannelConnectorBase* connector,
                              runtime::socket::handle_type handle) noexcept
        {
            ++connectSuccessCalls;
            lastConnector = connector;
            lastHandle = handle;
        }

        void OnConnectFailed(runtime::ProtocolChannelConnectorBase* connector) noexcept
        {
            ++connectFailedCalls;
            lastConnector = connector;
        }

        std::int32_t setTimer(runtime::TimerHandler* handler,
                              const std::uint32_t delay,
                              const std::uint32_t interval) noexcept
        {
            lastTimerHandler = handler;
            lastDelay = delay;
            lastInterval = interval;
            return timerResult;
        }

        void CancelTimer(runtime::TimerHandler* handler) noexcept
        {
            ++cancelTimerCalls;
            lastTimerHandler = handler;
        }

        runtime::ProtocolChannelConnectorBase* lastConnector{nullptr};
        runtime::TimerHandler* lastTimerHandler{nullptr};
        runtime::socket::handle_type lastHandle{RUNTIME_CORE_INVALID_HANDLE};
        std::uint32_t lastDelay{0U};
        std::uint32_t lastInterval{0U};
        std::int32_t timerResult{0};
        int connectSuccessCalls{0};
        int connectFailedCalls{0};
        int cancelTimerCalls{0};
    };

    struct FakeSocketSpecificConnectorService
    {
        void OnConnectSucceed(runtime::ProtocolChannelConnectorBase* connector,
                              runtime::socket::handle_type handle) noexcept
        {
            ++connectSuccessCalls;
            lastConnector = connector;
            lastHandle = handle;
        }

        void OnConnectSucceedSocket(runtime::ProtocolChannelConnectorBase* connector,
                                    runtime::socket::handle_type handle) noexcept
        {
            ++connectSuccessSocketCalls;
            lastConnector = connector;
            lastHandle = handle;
        }

        void OnConnectFailed(runtime::ProtocolChannelConnectorBase* connector) noexcept
        {
            ++connectFailedCalls;
            lastConnector = connector;
        }

        std::int32_t setTimer(runtime::TimerHandler* handler,
                              const std::uint32_t delay,
                              const std::uint32_t interval) noexcept
        {
            lastTimerHandler = handler;
            lastDelay = delay;
            lastInterval = interval;
            return timerResult;
        }

        void CancelTimer(runtime::TimerHandler* handler) noexcept
        {
            ++cancelTimerCalls;
            lastTimerHandler = handler;
        }

        runtime::ProtocolChannelConnectorBase* lastConnector{nullptr};
        runtime::TimerHandler* lastTimerHandler{nullptr};
        runtime::socket::handle_type lastHandle{RUNTIME_CORE_INVALID_HANDLE};
        std::uint32_t lastDelay{0U};
        std::uint32_t lastInterval{0U};
        std::int32_t timerResult{0};
        int connectSuccessCalls{0};
        int connectSuccessSocketCalls{0};
        int connectFailedCalls{0};
        int cancelTimerCalls{0};
    };

    class FakeTimerHandler final : public runtime::TimerHandler
    {
    public:
        void OnTimer() noexcept override
        {
            ++onTimerCalls;
        }

        int onTimerCalls{0};
    };

    class TestChannelConnector final
        : public runtime::ProtocolChannelConnectorImpl<FakeConnectorService, FakeTransportBase, runtime::ProtocolChannelConnectorBase>
    {
    public:
        using Base = runtime::ProtocolChannelConnectorImpl<FakeConnectorService, FakeTransportBase, runtime::ProtocolChannelConnectorBase>;
        using Base::Base;
        using Base::CancelTimer;
        using Base::OnConnectFailed;
        using Base::OnConnectSucceededSocket;
        using Base::setTimer;
    };

    class TestSocketSpecificChannelConnector final
        : public runtime::ProtocolChannelConnectorImpl<FakeSocketSpecificConnectorService, FakeTransportBase, runtime::ProtocolChannelConnectorBase>
    {
    public:
        using Base = runtime::ProtocolChannelConnectorImpl<FakeSocketSpecificConnectorService, FakeTransportBase, runtime::ProtocolChannelConnectorBase>;
        using Base::Base;
        using Base::OnConnectSucceededSocket;
    };
}

TEST(ChannelConnectorImplTest, AccessorsAndStartConnectExposeConfiguredChannelState)
{
    FakeConnectorService service;
    runtime::IpAddress remote("10.1.1.7", 9100U);
    runtime::IpAddress local("127.0.0.1", 9200U);

    TestChannelConnector connector(service, 44U, remote, local, runtime::PROT_TYPE::kUdp);
    connector.connectResult = 17;

    EXPECT_EQ(connector.getHandleID(), 44U);
    EXPECT_EQ(connector.getRemoteAddr(), remote);
    EXPECT_EQ(connector.getLocalAddr(), local);
    EXPECT_EQ(connector.getProtType(), runtime::PROT_TYPE::kUdp);
    EXPECT_EQ(connector.StartConnect(321U), 17);
    EXPECT_EQ(connector.lastHost, std::string(remote.getIpAddr().c_str()));
    EXPECT_EQ(connector.lastPort, remote.getPort());
    EXPECT_EQ(connector.lastTimeoutMs, 321U);
}

TEST(ChannelConnectorImplTest, SuccessFailureAndTimerCallbacksDelegateToService)
{
    FakeConnectorService service;
    runtime::IpAddress remote("10.2.2.8", 9300U);
    runtime::IpAddress local("127.0.0.1", 9400U);

    TestChannelConnector connector(service, 77U, remote, local, runtime::PROT_TYPE::kTcp);
    FakeTimerHandler timer;
    service.timerResult = 29;

    connector.OnConnectSucceededSocket(55);
    EXPECT_EQ(service.connectSuccessCalls, 1);
    EXPECT_EQ(service.lastConnector, &connector);
    EXPECT_EQ(service.lastHandle, 55);
    EXPECT_EQ(connector.lastKeepAliveHandle, 55);

    connector.OnConnectFailed();
    EXPECT_EQ(service.connectFailedCalls, 1);
    EXPECT_EQ(service.lastConnector, &connector);

    EXPECT_EQ(connector.setTimer(&timer, 100U, 25U), 29);
    EXPECT_EQ(service.lastTimerHandler, &timer);
    EXPECT_EQ(service.lastDelay, 100U);
    EXPECT_EQ(service.lastInterval, 25U);

    connector.CancelTimer(&timer);
    EXPECT_EQ(service.cancelTimerCalls, 1);
    EXPECT_EQ(service.lastTimerHandler, &timer);
}

TEST(ChannelConnectorImplTest, SocketSpecificSuccessCallbackTakesPriorityWhenServiceProvidesBoth)
{
    FakeSocketSpecificConnectorService service;
    runtime::IpAddress remote("10.4.4.10", 9700U);
    runtime::IpAddress local("127.0.0.1", 9800U);

    TestSocketSpecificChannelConnector connector(service, 99U, remote, local, runtime::PROT_TYPE::kTcp);

    connector.OnConnectSucceededSocket(123);

    EXPECT_EQ(service.connectSuccessCalls, 0);
    EXPECT_EQ(service.connectSuccessSocketCalls, 1);
    EXPECT_EQ(service.lastConnector, &connector);
    EXPECT_EQ(service.lastHandle, 123);
    EXPECT_EQ(connector.lastKeepAliveHandle, 123);
}
