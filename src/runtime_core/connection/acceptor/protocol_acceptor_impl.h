// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

/**
 * @file protocol_acceptor_impl.h
 * @brief Unified implementation for Protocol Acceptors (Policy-based Design)
 */
#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/connection/acceptor/protocol_acceptor_base.h"
#include "runtime_core/connection/detail_protocol.h"

namespace runtime
{
    /**
     * @brief Unified implementation for Protocol Acceptors
     *
     * @tparam SERVICE_TYPE The service type
     * @tparam TRANSPORT_BASE The transport base class (for the trimmed tree this is TCP-only)
     * @tparam ACCEPTOR_BASE_INTERFACE The abstract base interface (e.g., ProtocolAcceptorBase)
     */
    template <typename SERVICE_TYPE, typename TRANSPORT_BASE, typename ACCEPTOR_BASE_INTERFACE>
#if CPP_STANDARD >= 20
    requires detail_protocol::AcceptorService<SERVICE_TYPE>
#endif
    class ProtocolAcceptorImpl : public TRANSPORT_BASE, public ACCEPTOR_BASE_INTERFACE
    {
    public:
        using Base = TRANSPORT_BASE;

        explicit ProtocolAcceptorImpl(SERVICE_TYPE& svc) noexcept
            : Base(svc)
            , m_service(svc)
        {
        }

        virtual ~ProtocolAcceptorImpl() noexcept
        {
            Close();
        }

        // === ACCEPTOR_BASE_INTERFACE Interface ===

        [[nodiscard]] std::int32_t Open(const RuntimeString& addr, std::uint16_t port) noexcept override
        {
            return Base::Open(addr, port);
        }

        void Close() noexcept override
        {
            Base::Close();
        }

        [[nodiscard]] runtime::socket::handle_type getHandle() const noexcept override
        {
            return Base::getHandle();
        }

        [[nodiscard]] std::int32_t RegisterInterest(const runtime::socket::react_mask_t mask) noexcept override
        {
            return m_service.RegisterHandler(this, mask);
        }

        [[nodiscard]] std::int32_t UnregisterInterest(const runtime::socket::react_mask_t mask) noexcept override
        {
            return m_service.UnregisterHandler(this, mask);
        }

    protected:
        // === Callbacks from Transport Base ===

        void OnAccepted(runtime::socket::handle_type handle) noexcept override
        {
            OnAcceptedSocket(handle);
        }

        void OnAcceptedSocket(runtime::socket::handle_type handle) noexcept override
        {
            Base::setTcpKeepAlive(runtime::socket::SocketView(handle));
            detail_protocol::DispatchOnAccept(m_service, handle);
        }

    private:
        SERVICE_TYPE& m_service;
    };
} // namespace runtime
