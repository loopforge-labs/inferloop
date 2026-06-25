// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>
#include <type_traits>

#include <gtest/gtest.h>

#include "runtime_core/connection/detail_protocol.h"

namespace
{
    struct LegacyAcceptService
    {
        void OnAccept(runtime::socket::handle_type handle) noexcept
        {
            lastHandle = handle;
        }

        runtime::socket::handle_type lastHandle{RUNTIME_CORE_INVALID_HANDLE};
    };

    struct SocketAcceptService
    {
        void OnAcceptSocket(runtime::socket::handle_type handle) noexcept
        {
            lastHandle = handle;
        }

        runtime::socket::handle_type lastHandle{RUNTIME_CORE_INVALID_HANDLE};
    };

    struct FakeConnectorBase {};

    struct LegacyConnectorService
    {
        void OnConnectSucceed(FakeConnectorBase* connector, runtime::socket::handle_type handle) noexcept
        {
            lastConnector = connector;
            lastHandle = handle;
        }

        void OnConnectFailed(FakeConnectorBase* connector) noexcept
        {
            failedConnector = connector;
        }

        std::int32_t setTimer([[maybe_unused]] runtime::TimerHandler* th,
                              [[maybe_unused]] std::uint32_t delay,
                              [[maybe_unused]] std::uint32_t interval) noexcept
        {
            return 0;
        }

        void CancelTimer([[maybe_unused]] runtime::TimerHandler* th) noexcept
        {
        }

        FakeConnectorBase* lastConnector{nullptr};
        FakeConnectorBase* failedConnector{nullptr};
        runtime::socket::handle_type lastHandle{RUNTIME_CORE_INVALID_HANDLE};
    };

    struct SocketConnectorService
    {
        void OnConnectSucceedSocket(FakeConnectorBase* connector, runtime::socket::handle_type handle) noexcept
        {
            lastConnector = connector;
            lastHandle = handle;
        }

        void OnConnectFailed([[maybe_unused]] FakeConnectorBase* connector) noexcept
        {
        }

        std::int32_t setTimer([[maybe_unused]] runtime::TimerHandler* th,
                              [[maybe_unused]] std::uint32_t delay,
                              [[maybe_unused]] std::uint32_t interval) noexcept
        {
            return 0;
        }

        void CancelTimer([[maybe_unused]] runtime::TimerHandler* th) noexcept
        {
        }

        FakeConnectorBase* lastConnector{nullptr};
        runtime::socket::handle_type lastHandle{RUNTIME_CORE_INVALID_HANDLE};
    };
}

TEST(DetailProtocolTest, DispatchOnAcceptPrefersAvailableCallbackShape)
{
    LegacyAcceptService legacy;
    SocketAcceptService socketStyle;

    runtime::detail_protocol::DispatchOnAccept(legacy, 11);
    runtime::detail_protocol::DispatchOnAccept(socketStyle, 22);

    EXPECT_EQ(legacy.lastHandle, 11);
    EXPECT_EQ(socketStyle.lastHandle, 22);
}

TEST(DetailProtocolTest, DispatchOnConnectSucceedSupportsLegacyAndSocketCallbacks)
{
    FakeConnectorBase connector;
    LegacyConnectorService legacy;
    SocketConnectorService socketStyle;

    runtime::detail_protocol::DispatchOnConnectSucceed(legacy, &connector, 33);
    runtime::detail_protocol::DispatchOnConnectSucceed(socketStyle, &connector, 44);

    EXPECT_EQ(legacy.lastConnector, &connector);
    EXPECT_EQ(legacy.lastHandle, 33);
    EXPECT_EQ(socketStyle.lastConnector, &connector);
    EXPECT_EQ(socketStyle.lastHandle, 44);
}

TEST(DetailProtocolTest, ConceptsRecognizeSupportedServiceShapes)
{
#if CPP_STANDARD >= 20
    static_assert(runtime::detail_protocol::AcceptorService<LegacyAcceptService>);
    static_assert(runtime::detail_protocol::AcceptorService<SocketAcceptService>);
    static_assert(runtime::detail_protocol::ConnectorService<LegacyConnectorService, FakeConnectorBase>);
    static_assert(runtime::detail_protocol::ConnectorService<SocketConnectorService, FakeConnectorBase>);
#endif
    SUCCEED();
}
