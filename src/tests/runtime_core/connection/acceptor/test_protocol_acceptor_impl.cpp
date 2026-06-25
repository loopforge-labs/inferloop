// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>
#include <string>

#include <gtest/gtest.h>

#include "runtime_core/connection/acceptor/protocol_acceptor_impl.h"

namespace
{
    class FakeTcpAcceptorTransport;

    struct FakeAcceptorService
    {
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

    struct GenericOnlyAcceptorService
    {
        void OnAccept(runtime::socket::handle_type handle) noexcept
        {
            ++onAcceptCalls;
            lastAcceptedHandle = handle;
        }

        std::int32_t RegisterHandler(runtime::ProtocolAcceptorBase*, runtime::socket::react_mask_t) noexcept
        {
            return 0;
        }

        std::int32_t UnregisterHandler(runtime::ProtocolAcceptorBase*, runtime::socket::react_mask_t) noexcept
        {
            return 0;
        }

        runtime::socket::handle_type lastAcceptedHandle{RUNTIME_CORE_INVALID_HANDLE};
        int onAcceptCalls{0};
    };

    class GenericOnlyFakeTransport
    {
    public:
        explicit GenericOnlyFakeTransport(GenericOnlyAcceptorService&) noexcept
        {
        }

        virtual ~GenericOnlyFakeTransport() noexcept = default;

        virtual std::int32_t Open(const runtime::RuntimeString&, std::uint16_t) noexcept
        {
            return 0;
        }

        virtual void Close() noexcept
        {
        }

        [[nodiscard]] virtual runtime::socket::handle_type getHandle() const noexcept
        {
            return RUNTIME_CORE_INVALID_HANDLE;
        }

        virtual void setTcpKeepAlive(runtime::socket::SocketView socket) noexcept
        {
            lastKeepAliveHandle = socket.getHandle();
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
    };

    class TestProtocolAcceptor final
        : public runtime::ProtocolAcceptorImpl<FakeAcceptorService, FakeTcpAcceptorTransport, runtime::ProtocolAcceptorBase>
    {
    public:
        using Base = runtime::ProtocolAcceptorImpl<FakeAcceptorService, FakeTcpAcceptorTransport, runtime::ProtocolAcceptorBase>;
        using Base::Base;
        using Base::OnAccepted;
        using Base::OnAcceptedSocket;
    };

    class TestGenericProtocolAcceptor final
        : public runtime::ProtocolAcceptorImpl<GenericOnlyAcceptorService, GenericOnlyFakeTransport, runtime::ProtocolAcceptorBase>
    {
    public:
        using Base = runtime::ProtocolAcceptorImpl<GenericOnlyAcceptorService, GenericOnlyFakeTransport, runtime::ProtocolAcceptorBase>;
        using Base::Base;
        using Base::OnAcceptedSocket;
    };
}

TEST(ProtocolAcceptorImplTest, ForwardsOpenInterestAndAcceptCallbacks)
{
    FakeTcpAcceptorTransport::ResetStats();

    FakeAcceptorService service;
    service.nextHandle = 51;
    service.registerResult = 7;
    service.unregisterResult = 9;

    {
        TestProtocolAcceptor acceptor(service);

        EXPECT_EQ(acceptor.Open(runtime::RuntimeString("127.0.0.1"), 8080U), 0);
        EXPECT_EQ(service.lastOpenedAddr, "127.0.0.1");
        EXPECT_EQ(service.lastOpenedPort, 8080U);
        EXPECT_EQ(service.openCalls, 1);
        EXPECT_EQ(acceptor.getHandle(), 51);
        EXPECT_EQ(acceptor.getSocketView().getHandle(), 51);

        EXPECT_EQ(acceptor.RegisterInterest(0x21U), 7);
        EXPECT_EQ(service.lastRegisteredAcceptor, &acceptor);
        EXPECT_EQ(service.lastRegisterMask, 0x21U);

        EXPECT_EQ(acceptor.UnregisterInterest(0x42U), 9);
        EXPECT_EQ(service.lastUnregisteredAcceptor, &acceptor);
        EXPECT_EQ(service.lastUnregisterMask, 0x42U);

        acceptor.OnAccepted(73);
        EXPECT_EQ(service.lastAcceptedHandle, 73);
        EXPECT_EQ(service.onAcceptCalls, 0);
        EXPECT_EQ(service.onAcceptSocketCalls, 1);
        EXPECT_EQ(acceptor.lastKeepAliveHandle, 73);

        acceptor.Close();
        EXPECT_EQ(acceptor.getHandle(), RUNTIME_CORE_INVALID_HANDLE);
    }

    EXPECT_EQ(FakeTcpAcceptorTransport::totalCloseCalls, 1);
    EXPECT_EQ(FakeTcpAcceptorTransport::destructorCount, 1);
}

TEST(ProtocolAcceptorImplTest, FallsBackToGenericAcceptCallbackWhenSocketSpecificOneIsAbsent)
{
    GenericOnlyAcceptorService service;
    TestGenericProtocolAcceptor acceptor(service);

    acceptor.OnAcceptedSocket(144);

    EXPECT_EQ(service.onAcceptCalls, 1);
    EXPECT_EQ(service.lastAcceptedHandle, 144);
    EXPECT_EQ(acceptor.lastKeepAliveHandle, 144);
}
