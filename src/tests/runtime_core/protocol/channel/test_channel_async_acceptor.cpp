// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>
#include <string>

#include <gtest/gtest.h>

#include "runtime_core/protocol/channel/channel_async_acceptor.h"

namespace
{
    class FakeTcpAcceptorTransport;

    struct FakeAcceptorService
    {
        using TcpAcceptor = FakeTcpAcceptorTransport;

        void OnAccept(runtime::socket::handle_type handle) noexcept
        {
            ++onAcceptCalls;
            lastAcceptedHandle = handle;
        }

        void OnAcceptSocket(runtime::socket::handle_type handle) noexcept
        {
            ++onAcceptSocketCalls;
            lastAcceptedHandle = handle;
        }

        std::int32_t RegisterHandler(runtime::ProtocolAcceptorBase* acceptor,
                                     runtime::socket::react_mask_t mask) noexcept
        {
            lastRegisteredAcceptor = acceptor;
            lastRegisterMask = mask;
            return registerResult;
        }

        std::int32_t UnregisterHandler(runtime::ProtocolAcceptorBase* acceptor,
                                       runtime::socket::react_mask_t mask) noexcept
        {
            lastUnregisteredAcceptor = acceptor;
            lastUnregisterMask = mask;
            return unregisterResult;
        }

        std::int32_t openResult{0};
        std::int32_t registerResult{0};
        std::int32_t unregisterResult{0};
        runtime::socket::handle_type nextHandle{41};
        runtime::socket::handle_type lastAcceptedHandle{RUNTIME_CORE_INVALID_HANDLE};
        runtime::ProtocolAcceptorBase* lastRegisteredAcceptor{nullptr};
        runtime::ProtocolAcceptorBase* lastUnregisteredAcceptor{nullptr};
        runtime::socket::react_mask_t lastRegisterMask{0U};
        runtime::socket::react_mask_t lastUnregisterMask{0U};
        std::string lastOpenedAddr;
        std::uint16_t lastOpenedPort{0U};
        int openCalls{0};
        int onAcceptCalls{0};
        int onAcceptSocketCalls{0};
    };

    class FakeTcpAcceptorTransport
    {
    public:
        explicit FakeTcpAcceptorTransport(FakeAcceptorService& service) noexcept
            : m_service(service)
        {
        }

        virtual ~FakeTcpAcceptorTransport() noexcept
        {
            ++destructorCount;
        }

        virtual std::int32_t Open(const runtime::RuntimeString& addr, std::uint16_t port) noexcept
        {
            ++m_service.openCalls;
            m_service.lastOpenedAddr = addr.c_str();
            m_service.lastOpenedPort = port;
            m_handle = (m_service.openResult == 0) ? m_service.nextHandle : RUNTIME_CORE_INVALID_HANDLE;
            return m_service.openResult;
        }

        virtual void Close() noexcept
        {
            if (m_handle != RUNTIME_CORE_INVALID_HANDLE)
            {
                ++totalCloseCalls;
                m_handle = RUNTIME_CORE_INVALID_HANDLE;
            }
        }

        [[nodiscard]] virtual runtime::socket::handle_type getHandle() const noexcept
        {
            return m_handle;
        }

        virtual void setTcpKeepAlive(runtime::socket::SocketView socket) noexcept
        {
            lastKeepAliveHandle = socket.getHandle();
        }

        static void ResetStats() noexcept
        {
            totalCloseCalls = 0;
            destructorCount = 0;
        }

    protected:
        virtual void OnAccepted(runtime::socket::handle_type) noexcept
        {
        }

        virtual void OnAcceptedSocket(runtime::socket::handle_type) noexcept
        {
        }

    public:
        runtime::socket::handle_type lastKeepAliveHandle{RUNTIME_CORE_INVALID_HANDLE};
        static inline int totalCloseCalls = 0;
        static inline int destructorCount = 0;

    private:
        FakeAcceptorService& m_service;
        runtime::socket::handle_type m_handle{RUNTIME_CORE_INVALID_HANDLE};
    };
}

TEST(ChannelAsyncAcceptorTest, RejectsUnsupportedProtocolAndSupportsReopen)
{
    FakeTcpAcceptorTransport::ResetStats();

    FakeAcceptorService service;
    service.registerResult = 5;
    service.unregisterResult = 6;
    service.nextHandle = 101;

    runtime::ChannelAsyncAcceptor<FakeAcceptorService> acceptor(service);

    EXPECT_EQ(acceptor.getHandle(), RUNTIME_CORE_INVALID_HANDLE);
    EXPECT_EQ(acceptor.getSocketView().getHandle(), RUNTIME_CORE_INVALID_HANDLE);
    EXPECT_EQ(acceptor.RegisterInterest(0x11U), -1);
    EXPECT_EQ(acceptor.UnregisterInterest(0x12U), -1);

    EXPECT_EQ(acceptor.Open(runtime::RuntimeString("127.0.0.1"), 9000U, runtime::PROT_TYPE::kUdp), -1);
    EXPECT_EQ(service.openCalls, 0);
    EXPECT_EQ(FakeTcpAcceptorTransport::destructorCount, 0);

    EXPECT_EQ(acceptor.Open(runtime::RuntimeString("127.0.0.1"), 9000U, runtime::PROT_TYPE::kTcp), 0);
    EXPECT_EQ(service.openCalls, 1);
    EXPECT_EQ(service.lastOpenedAddr, "127.0.0.1");
    EXPECT_EQ(service.lastOpenedPort, 9000U);
    EXPECT_EQ(acceptor.getHandle(), 101);
    EXPECT_EQ(acceptor.getSocketView().getHandle(), 101);

    EXPECT_EQ(acceptor.RegisterInterest(0x13U), 5);
    EXPECT_NE(service.lastRegisteredAcceptor, nullptr);
    EXPECT_EQ(service.lastRegisterMask, 0x13U);

    EXPECT_EQ(acceptor.UnregisterInterest(0x14U), 6);
    EXPECT_NE(service.lastUnregisteredAcceptor, nullptr);
    EXPECT_EQ(service.lastUnregisterMask, 0x14U);

    service.nextHandle = 202;
    EXPECT_EQ(acceptor.Open(runtime::RuntimeString("127.0.0.1"), 9001U, runtime::PROT_TYPE::kTcp), 0);
    EXPECT_EQ(service.openCalls, 2);
    EXPECT_EQ(service.lastOpenedPort, 9001U);
    EXPECT_EQ(acceptor.getHandle(), 202);
    EXPECT_EQ(FakeTcpAcceptorTransport::totalCloseCalls, 1);
    EXPECT_EQ(FakeTcpAcceptorTransport::destructorCount, 1);

    acceptor.Close();
    EXPECT_EQ(acceptor.getHandle(), RUNTIME_CORE_INVALID_HANDLE);
    EXPECT_EQ(acceptor.getSocketView().getHandle(), RUNTIME_CORE_INVALID_HANDLE);
    EXPECT_EQ(FakeTcpAcceptorTransport::totalCloseCalls, 2);
    EXPECT_EQ(FakeTcpAcceptorTransport::destructorCount, 2);
}

TEST(ChannelAsyncAcceptorTest, DeletesFailedTcpAcceptorInstances)
{
    FakeTcpAcceptorTransport::ResetStats();

    FakeAcceptorService service;
    service.openResult = -1;

    runtime::ChannelAsyncAcceptor<FakeAcceptorService> acceptor(service);

    EXPECT_EQ(acceptor.Open(runtime::RuntimeString("127.0.0.1"), 7000U, runtime::PROT_TYPE::kTcp), -1);
    EXPECT_EQ(service.openCalls, 1);
    EXPECT_EQ(service.lastOpenedAddr, "127.0.0.1");
    EXPECT_EQ(service.lastOpenedPort, 7000U);
    EXPECT_EQ(acceptor.getHandle(), RUNTIME_CORE_INVALID_HANDLE);
    EXPECT_EQ(acceptor.RegisterInterest(0x31U), -1);
    EXPECT_EQ(FakeTcpAcceptorTransport::destructorCount, 1);
}
