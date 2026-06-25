// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>
#include <type_traits>
#include <utility>

#include <gtest/gtest.h>

#define private public
#include "runtime_core/protocol/channel/channel_client_service.h"
#undef private

namespace
{
    class FakeChannelConnector final : public runtime::ProtocolChannelConnectorBase
    {
    public:
        FakeChannelConnector(const std::uint32_t handleID,
                             const runtime::IpAddress& remoteAddr,
                             const runtime::IpAddress& localAddr,
                             const runtime::PROT_TYPE protType) noexcept
            : m_handleID(handleID)
            , m_remoteAddr(remoteAddr)
            , m_localAddr(localAddr)
            , m_protType(protType)
        {
        }

        ~FakeChannelConnector() noexcept override
        {
            ++destructorCalls;
            lastDestroyedHandleID = m_handleID;
        }

        std::int32_t StartConnect(const std::uint32_t timeoutMs = 5000) noexcept override
        {
            ++startConnectCalls;
            lastTimeoutMs = timeoutMs;
            return startConnectResult;
        }

        void Close() noexcept override
        {
            ++closeCalls;
            ++totalCloseCalls;
            lastClosedHandleID = m_handleID;
        }

        [[nodiscard]] std::uint32_t getHandleID() const noexcept override
        {
            return m_handleID;
        }

        [[nodiscard]] const runtime::IpAddress& getRemoteAddr() const noexcept override
        {
            return m_remoteAddr;
        }

        [[nodiscard]] const runtime::IpAddress& getLocalAddr() const noexcept override
        {
            return m_localAddr;
        }

        [[nodiscard]] runtime::PROT_TYPE getProtType() const noexcept override
        {
            return m_protType;
        }

        static void ResetStats() noexcept
        {
            destructorCalls = 0;
            totalCloseCalls = 0;
            lastClosedHandleID = 0U;
            lastDestroyedHandleID = 0U;
        }

        std::int32_t startConnectResult{0};
        int startConnectCalls{0};
        std::uint32_t lastTimeoutMs{0U};

        static inline int destructorCalls = 0;
        static inline int totalCloseCalls = 0;
        static inline std::uint32_t lastClosedHandleID = 0U;
        static inline std::uint32_t lastDestroyedHandleID = 0U;

    private:
        std::uint32_t m_handleID{0U};
        runtime::IpAddress m_remoteAddr;
        runtime::IpAddress m_localAddr;
        runtime::PROT_TYPE m_protType{runtime::PROT_TYPE::kTcp};
        int closeCalls{0};
    };

    class TestChannelClientService final : public runtime::ChannelClientService
    {
    public:
        using runtime::ChannelClientService::CancelConnect;
        using runtime::ChannelClientService::DisconnectByHandleID;
        using runtime::ChannelClientService::DoConnect;
        using runtime::ChannelClientService::OnExit;
        using runtime::ChannelClientService::OnTimeout;
        using runtime::ChannelClientService::ReconnectImmediately;

        ChannelHandler* AllocateChannelServiceHandler() noexcept override
        {
            return nullptr;
        }

    protected:
        std::int32_t OnConnectFailedNotify(const runtime::IpAddress& remoteAddr, const std::uint32_t handleID) noexcept override
        {
            ++onConnectFailedNotifyCalls;
            lastFailedRemoteAddr = remoteAddr;
            lastFailedHandleID = handleID;
            return onConnectFailedNotifyResult;
        }

        bool OnChannelConnected(const runtime::socket::handle_type handle,
                                const std::uint32_t handleID,
                                const runtime::IpAddress& remoteAddr,
                                const runtime::IpAddress& localAddr,
                                const runtime::PROT_TYPE protType) noexcept override
        {
            ++onChannelConnectedCalls;
            lastConnectedSocketHandle = handle;
            lastConnectedHandleID = handleID;
            lastConnectedRemoteAddr = remoteAddr;
            lastConnectedLocalAddr = localAddr;
            lastConnectedProtType = protType;
            return onChannelConnectedResult;
        }

    public:
        std::int32_t onConnectFailedNotifyResult{1};
        bool onChannelConnectedResult{true};
        int onConnectFailedNotifyCalls{0};
        int onChannelConnectedCalls{0};
        runtime::socket::handle_type lastConnectedSocketHandle{RUNTIME_CORE_INVALID_HANDLE};
        std::uint32_t lastConnectedHandleID{0U};
        std::uint32_t lastFailedHandleID{0U};
        runtime::IpAddress lastConnectedRemoteAddr;
        runtime::IpAddress lastConnectedLocalAddr;
        runtime::IpAddress lastFailedRemoteAddr;
        runtime::PROT_TYPE lastConnectedProtType{runtime::PROT_TYPE::kTcp};
    };

    using ReconnectTimerPtr = decltype(std::declval<TestChannelClientService>().m_reconnectTimerHandlerMap)::mapped_type;
    using ReconnectTimerHandler = std::remove_pointer_t<ReconnectTimerPtr>;

    struct FakeClientHandler
    {
        FakeClientHandler(const std::uint32_t handleID,
                          const runtime::IpAddress& remoteAddr,
                          const runtime::IpAddress& localAddr,
                          const runtime::PROT_TYPE protType,
                          const bool closeResultValue) noexcept
            : m_handleID(handleID)
            , m_remoteAddr(remoteAddr)
            , m_localAddr(localAddr)
            , m_protType(protType)
            , m_closeResult(closeResultValue)
        {
        }

        ~FakeClientHandler() noexcept
        {
            ++destructorCalls;
            lastDestroyedHandleID = m_handleID;
        }

        bool Close() noexcept
        {
            ++closeCalls;
            return m_closeResult;
        }

        [[nodiscard]] const runtime::IpAddress& getRemoteAddr() const noexcept
        {
            return m_remoteAddr;
        }

        [[nodiscard]] const runtime::IpAddress& getLocalAddr() const noexcept
        {
            return m_localAddr;
        }

        [[nodiscard]] std::uint32_t getHandleID() const noexcept
        {
            return m_handleID;
        }

        [[nodiscard]] runtime::PROT_TYPE getProtType() const noexcept
        {
            return m_protType;
        }

        static void ResetStats() noexcept
        {
            destructorCalls = 0;
            lastDestroyedHandleID = 0U;
        }

        std::uint32_t m_handleID{0U};
        runtime::IpAddress m_remoteAddr;
        runtime::IpAddress m_localAddr;
        runtime::PROT_TYPE m_protType{runtime::PROT_TYPE::kTcp};
        bool m_closeResult{false};
        int closeCalls{0};

        static inline int destructorCalls = 0;
        static inline std::uint32_t lastDestroyedHandleID = 0U;
    };
} // namespace

TEST(ChannelClientServiceTest, OnConnectSucceedSocketNotifiesAndReleasesTrackedConnector)
{
    FakeChannelConnector::ResetStats();

    TestChannelClientService service;
    auto* connector = RUNTIME_CORE_NEW(
        FakeChannelConnector,
        18U,
        runtime::IpAddress("10.1.1.1", 9001U),
        runtime::IpAddress("127.0.0.1", 7001U),
        runtime::PROT_TYPE::kTcp);
    ASSERT_NE(connector, nullptr);
    service.m_channelConnectorMap.emplace(connector->getHandleID(), connector);

    service.OnConnectSucceedSocket(connector, 55);

    EXPECT_EQ(service.onChannelConnectedCalls, 1);
    EXPECT_EQ(service.lastConnectedSocketHandle, 55);
    EXPECT_EQ(service.lastConnectedHandleID, 18U);
    EXPECT_EQ(service.lastConnectedRemoteAddr, runtime::IpAddress("10.1.1.1", 9001U));
    EXPECT_EQ(service.lastConnectedLocalAddr, runtime::IpAddress("127.0.0.1", 7001U));
    EXPECT_EQ(service.lastConnectedProtType, runtime::PROT_TYPE::kTcp);
    EXPECT_TRUE(service.m_channelConnectorMap.empty());
    EXPECT_EQ(FakeChannelConnector::totalCloseCalls, 1);
    EXPECT_EQ(FakeChannelConnector::destructorCalls, 1);
    EXPECT_EQ(FakeChannelConnector::lastClosedHandleID, 18U);
    EXPECT_EQ(FakeChannelConnector::lastDestroyedHandleID, 18U);
}

TEST(ChannelClientServiceTest, OnConnectFailedWithoutRetryReleasesTrackedConnector)
{
    FakeChannelConnector::ResetStats();

    TestChannelClientService service;
    service.onConnectFailedNotifyResult = 1;

    auto* connector = RUNTIME_CORE_NEW(
        FakeChannelConnector,
        27U,
        runtime::IpAddress("10.2.2.2", 9002U),
        runtime::IpAddress("127.0.0.1", 7002U),
        runtime::PROT_TYPE::kTcp);
    ASSERT_NE(connector, nullptr);
    service.m_channelConnectorMap.emplace(connector->getHandleID(), connector);

    service.OnConnectFailed(connector);

    EXPECT_EQ(service.onConnectFailedNotifyCalls, 1);
    EXPECT_EQ(service.lastFailedHandleID, 27U);
    EXPECT_EQ(service.lastFailedRemoteAddr, runtime::IpAddress("10.2.2.2", 9002U));
    EXPECT_TRUE(service.m_channelConnectorMap.empty());
    EXPECT_TRUE(service.m_reconnectTimerHandlerMap.empty());
    EXPECT_EQ(FakeChannelConnector::totalCloseCalls, 1);
    EXPECT_EQ(FakeChannelConnector::destructorCalls, 1);
}

TEST(ChannelClientServiceTest, OnConnectFailedWithRetrySchedulesReconnectAndReleasesConnector)
{
    FakeChannelConnector::ResetStats();

    TestChannelClientService service;
    service.onConnectFailedNotifyResult = 0;

    auto* connector = RUNTIME_CORE_NEW(
        FakeChannelConnector,
        28U,
        runtime::IpAddress("10.2.2.3", 9003U),
        runtime::IpAddress("127.0.0.1", 7003U),
        runtime::PROT_TYPE::kTcp);
    ASSERT_NE(connector, nullptr);
    service.m_channelConnectorMap.emplace(connector->getHandleID(), connector);

    service.OnConnectFailed(connector);

    EXPECT_EQ(service.onConnectFailedNotifyCalls, 1);
    EXPECT_EQ(service.lastFailedHandleID, 28U);
    EXPECT_EQ(service.lastFailedRemoteAddr, runtime::IpAddress("10.2.2.3", 9003U));
    EXPECT_TRUE(service.m_channelConnectorMap.empty());
    ASSERT_EQ(service.m_reconnectTimerHandlerMap.size(), 1U);
    const auto it = service.m_reconnectTimerHandlerMap.find(28U);
    ASSERT_NE(it, service.m_reconnectTimerHandlerMap.end());
    ASSERT_NE(it->second, nullptr);
    EXPECT_EQ(it->second->m_handleID, 28U);
    EXPECT_EQ(it->second->m_remoteAddr, runtime::IpAddress("10.2.2.3", 9003U));
    EXPECT_EQ(it->second->m_localAddr, runtime::IpAddress("127.0.0.1", 7003U));
    EXPECT_EQ(it->second->m_protType, runtime::PROT_TYPE::kTcp);
    EXPECT_EQ(FakeChannelConnector::totalCloseCalls, 1);
    EXPECT_EQ(FakeChannelConnector::destructorCalls, 1);

    RUNTIME_CORE_DELETE(it->second);
    service.m_reconnectTimerHandlerMap.clear();
}

TEST(ChannelClientServiceTest, DoConnectRejectsUnsupportedProtocolWithoutTrackingState)
{
    TestChannelClientService service;
    runtime::IpAddress remote("10.6.6.6", 9066U);

    EXPECT_EQ(service.DoConnect(remote, 106U, runtime::PROT_TYPE::kUdp), -1);
    EXPECT_TRUE(service.m_channelConnectorMap.empty());
    EXPECT_TRUE(service.m_reconnectTimerHandlerMap.empty());
    EXPECT_EQ(service.onConnectFailedNotifyCalls, 0);
    EXPECT_EQ(service.onChannelConnectedCalls, 0);
}

TEST(ChannelClientServiceTest, DoConnectRejectsInvalidRemoteAddressWithoutTrackingState)
{
    TestChannelClientService service;

    runtime::IpAddress invalidIp("not-an-ip", 9077U);
    EXPECT_EQ(service.DoConnect(invalidIp, 107U, runtime::PROT_TYPE::kTcp), -1);
    EXPECT_TRUE(service.m_channelConnectorMap.empty());
    EXPECT_TRUE(service.m_reconnectTimerHandlerMap.empty());

    runtime::IpAddress emptyIp;
    EXPECT_EQ(service.DoConnect(emptyIp, 108U, runtime::PROT_TYPE::kTcp), -1);
    EXPECT_TRUE(service.m_channelConnectorMap.empty());
    EXPECT_TRUE(service.m_reconnectTimerHandlerMap.empty());
}

TEST(ChannelClientServiceTest, DoConnectRejectsDuplicateHandleIdWithoutReplacingTrackedConnector)
{
    FakeChannelConnector::ResetStats();

    TestChannelClientService service;
    auto* existingConnector = RUNTIME_CORE_NEW(
        FakeChannelConnector,
        109U,
        runtime::IpAddress("10.6.6.9", 9069U),
        runtime::IpAddress("127.0.0.1", 7069U),
        runtime::PROT_TYPE::kTcp);
    ASSERT_NE(existingConnector, nullptr);
    service.m_channelConnectorMap.emplace(109U, existingConnector);

    runtime::IpAddress remote("10.6.6.10", 9070U);
    EXPECT_EQ(service.DoConnect(remote, 109U, runtime::PROT_TYPE::kTcp), -1);

    ASSERT_EQ(service.m_channelConnectorMap.size(), 1U);
    EXPECT_EQ(service.m_channelConnectorMap.at(109U), existingConnector);
    EXPECT_TRUE(service.m_reconnectTimerHandlerMap.empty());
    EXPECT_EQ(service.onConnectFailedNotifyCalls, 0);
    EXPECT_EQ(service.onChannelConnectedCalls, 0);
    EXPECT_EQ(FakeChannelConnector::totalCloseCalls, 0);
    EXPECT_EQ(FakeChannelConnector::destructorCalls, 0);

    service.DisconnectByHandleID(109U);
    EXPECT_TRUE(service.m_channelConnectorMap.empty());
    EXPECT_EQ(FakeChannelConnector::totalCloseCalls, 1);
    EXPECT_EQ(FakeChannelConnector::destructorCalls, 1);
}

TEST(ChannelClientServiceTest, CancelConnectRemovesOnlyMatchingConnectorsAndReconnectTimers)
{
    FakeChannelConnector::ResetStats();

    TestChannelClientService service;
    const runtime::IpAddress targetRemote("10.3.3.3", 9003U);
    const runtime::IpAddress otherRemote("10.9.9.9", 9099U);

    auto* targetConnector = RUNTIME_CORE_NEW(
        FakeChannelConnector,
        31U,
        targetRemote,
        runtime::IpAddress("127.0.0.1", 7003U),
        runtime::PROT_TYPE::kTcp);
    auto* otherConnector = RUNTIME_CORE_NEW(
        FakeChannelConnector,
        32U,
        otherRemote,
        runtime::IpAddress("127.0.0.1", 7004U),
        runtime::PROT_TYPE::kTcp);
    ASSERT_NE(targetConnector, nullptr);
    ASSERT_NE(otherConnector, nullptr);

    auto* targetTimer = RUNTIME_CORE_NEW(ReconnectTimerHandler, service, targetRemote, runtime::IpAddress(), 41U, runtime::PROT_TYPE::kTcp);
    auto* otherTimer = RUNTIME_CORE_NEW(ReconnectTimerHandler, service, otherRemote, runtime::IpAddress(), 42U, runtime::PROT_TYPE::kTcp);
    ASSERT_NE(targetTimer, nullptr);
    ASSERT_NE(otherTimer, nullptr);

    service.m_channelConnectorMap.emplace(31U, targetConnector);
    service.m_channelConnectorMap.emplace(32U, otherConnector);
    service.m_reconnectTimerHandlerMap.emplace(41U, targetTimer);
    service.m_reconnectTimerHandlerMap.emplace(42U, otherTimer);

    service.CancelConnect(targetRemote);

    EXPECT_EQ(service.m_channelConnectorMap.size(), 1U);
    EXPECT_EQ(service.m_channelConnectorMap.count(31U), 0U);
    EXPECT_EQ(service.m_channelConnectorMap.count(32U), 1U);
    EXPECT_EQ(service.m_reconnectTimerHandlerMap.size(), 1U);
    EXPECT_EQ(service.m_reconnectTimerHandlerMap.count(41U), 0U);
    EXPECT_EQ(service.m_reconnectTimerHandlerMap.count(42U), 1U);
    EXPECT_EQ(FakeChannelConnector::totalCloseCalls, 1);
    EXPECT_EQ(FakeChannelConnector::destructorCalls, 1);

    service.CancelConnect(otherRemote);
    EXPECT_TRUE(service.m_channelConnectorMap.empty());
    EXPECT_TRUE(service.m_reconnectTimerHandlerMap.empty());
    EXPECT_EQ(FakeChannelConnector::totalCloseCalls, 2);
    EXPECT_EQ(FakeChannelConnector::destructorCalls, 2);
}

TEST(ChannelClientServiceTest, OnConnectSucceedSocketStillReleasesConnectorWhenChannelConnectedFails)
{
    FakeChannelConnector::ResetStats();

    TestChannelClientService service;
    service.onChannelConnectedResult = false;

    auto* connector = RUNTIME_CORE_NEW(
        FakeChannelConnector,
        38U,
        runtime::IpAddress("10.3.3.8", 9038U),
        runtime::IpAddress("127.0.0.1", 7038U),
        runtime::PROT_TYPE::kTcp);
    ASSERT_NE(connector, nullptr);
    service.m_channelConnectorMap.emplace(connector->getHandleID(), connector);

    service.OnConnectSucceedSocket(connector, 66);

    EXPECT_EQ(service.onChannelConnectedCalls, 1);
    EXPECT_EQ(service.lastConnectedSocketHandle, 66);
    EXPECT_EQ(service.lastConnectedHandleID, 38U);
    EXPECT_TRUE(service.m_channelConnectorMap.empty());
    EXPECT_EQ(FakeChannelConnector::totalCloseCalls, 1);
    EXPECT_EQ(FakeChannelConnector::destructorCalls, 1);
}

TEST(ChannelClientServiceTest, DisconnectByHandleIdCleansConnectorOrReconnectTimerBranch)
{
    FakeChannelConnector::ResetStats();

    TestChannelClientService service;

    auto* connector = RUNTIME_CORE_NEW(
        FakeChannelConnector,
        51U,
        runtime::IpAddress("10.4.4.4", 9004U),
        runtime::IpAddress("127.0.0.1", 7005U),
        runtime::PROT_TYPE::kTcp);
    auto* timer = RUNTIME_CORE_NEW(
        ReconnectTimerHandler,
        service,
        runtime::IpAddress(),
        runtime::IpAddress(),
        61U,
        runtime::PROT_TYPE::kTcp);
    ASSERT_NE(connector, nullptr);
    ASSERT_NE(timer, nullptr);

    service.m_channelConnectorMap.emplace(51U, connector);
    service.m_reconnectTimerHandlerMap.emplace(61U, timer);

    service.DisconnectByHandleID(51U);
    EXPECT_EQ(service.m_channelConnectorMap.count(51U), 0U);
    EXPECT_EQ(service.m_reconnectTimerHandlerMap.count(61U), 1U);
    EXPECT_EQ(FakeChannelConnector::totalCloseCalls, 1);
    EXPECT_EQ(FakeChannelConnector::destructorCalls, 1);

    service.DisconnectByHandleID(61U);
    EXPECT_TRUE(service.m_reconnectTimerHandlerMap.empty());
}

TEST(ChannelClientServiceTest, OnTimeoutAndReconnectImmediatelyClearPendingReconnectTimer)
{
    TestChannelClientService service;

    auto* timeoutTimer = RUNTIME_CORE_NEW(
        ReconnectTimerHandler,
        service,
        runtime::IpAddress(),
        runtime::IpAddress(),
        71U,
        runtime::PROT_TYPE::kTcp);
    ASSERT_NE(timeoutTimer, nullptr);
    service.m_reconnectTimerHandlerMap.emplace(71U, timeoutTimer);

    service.OnTimeout(timeoutTimer);
    EXPECT_EQ(service.m_reconnectTimerHandlerMap.count(71U), 0U);

    auto* immediateTimer = RUNTIME_CORE_NEW(
        ReconnectTimerHandler,
        service,
        runtime::IpAddress(),
        runtime::IpAddress(),
        72U,
        runtime::PROT_TYPE::kTcp);
    ASSERT_NE(immediateTimer, nullptr);
    service.m_reconnectTimerHandlerMap.emplace(72U, immediateTimer);

    service.ReconnectImmediately(72U);
    EXPECT_EQ(service.m_reconnectTimerHandlerMap.count(72U), 0U);
}

TEST(ChannelClientServiceTest, OnClientNetworkErrorSchedulesReconnectTimerAndReleasesHandler)
{
    FakeClientHandler::ResetStats();

    TestChannelClientService service;
    auto* handler = RUNTIME_CORE_NEW(
        FakeClientHandler,
        81U,
        runtime::IpAddress("10.8.8.8", 9008U),
        runtime::IpAddress("127.0.0.1", 7008U),
        runtime::PROT_TYPE::kTcp,
        false);
    ASSERT_NE(handler, nullptr);

    service.OnClientNetworkError(handler);

    ASSERT_EQ(service.m_reconnectTimerHandlerMap.size(), 1U);
    const auto it = service.m_reconnectTimerHandlerMap.find(81U);
    ASSERT_NE(it, service.m_reconnectTimerHandlerMap.end());
    ASSERT_NE(it->second, nullptr);
    EXPECT_EQ(it->second->m_handleID, 81U);
    EXPECT_EQ(it->second->m_remoteAddr, runtime::IpAddress("10.8.8.8", 9008U));
    EXPECT_EQ(it->second->m_localAddr, runtime::IpAddress("127.0.0.1", 7008U));
    EXPECT_EQ(it->second->m_protType, runtime::PROT_TYPE::kTcp);
    EXPECT_EQ(FakeClientHandler::destructorCalls, 1);
    EXPECT_EQ(FakeClientHandler::lastDestroyedHandleID, 81U);
    RUNTIME_CORE_DELETE(it->second);
    service.m_reconnectTimerHandlerMap.clear();
}

TEST(ChannelClientServiceTest, OnClientNetworkErrorDuplicateReconnectHandleKeepsExistingTimer)
{
    FakeClientHandler::ResetStats();

    TestChannelClientService service;
    auto* existingTimer = RUNTIME_CORE_NEW(
        ReconnectTimerHandler,
        service,
        runtime::IpAddress("10.9.9.1", 9010U),
        runtime::IpAddress(),
        82U,
        runtime::PROT_TYPE::kTcp);
    auto* handler = RUNTIME_CORE_NEW(
        FakeClientHandler,
        82U,
        runtime::IpAddress("10.8.8.9", 9009U),
        runtime::IpAddress("127.0.0.1", 7009U),
        runtime::PROT_TYPE::kTcp,
        false);
    ASSERT_NE(existingTimer, nullptr);
    ASSERT_NE(handler, nullptr);
    service.m_reconnectTimerHandlerMap.emplace(82U, existingTimer);

    service.OnClientNetworkError(handler);

    ASSERT_EQ(service.m_reconnectTimerHandlerMap.size(), 1U);
    EXPECT_EQ(service.m_reconnectTimerHandlerMap.at(82U), existingTimer);
    EXPECT_EQ(FakeClientHandler::destructorCalls, 1);
    EXPECT_EQ(FakeClientHandler::lastDestroyedHandleID, 82U);
    RUNTIME_CORE_DELETE(existingTimer);
    service.m_reconnectTimerHandlerMap.clear();
}
