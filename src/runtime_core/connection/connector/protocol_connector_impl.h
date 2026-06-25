// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

/**
 * @file protocol_connector_impl.h
 * @brief Unified Template Implementation for Protocol Connectors
 */
#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/connection/connector/protocol_connector_base.h"
#include "runtime_core/timer/timer_handler.h"
#include "runtime_core/os/os_socket.h"
#include "runtime_core/connection/detail_protocol.h"

namespace runtime
{
    /**
     * @brief Generic Protocol Connector Implementation
     *
     * @tparam SERVICE_TYPE The service class type
     * @tparam TRANSPORT_BASE The underlying connector base (for the trimmed tree this is TCP-only)
     * @tparam CONNECTOR_BASE_INTERFACE The abstract base interface (e.g., ProtocolConnectorBase)
     */
    template <typename SERVICE_TYPE, typename TRANSPORT_BASE, typename CONNECTOR_BASE_INTERFACE>
#if CPP_STANDARD >= 20
    requires detail_protocol::ConnectorService<SERVICE_TYPE, CONNECTOR_BASE_INTERFACE>
#endif
    class ProtocolConnectorImpl : public TRANSPORT_BASE, public CONNECTOR_BASE_INTERFACE
    {
    public:
        using Base = TRANSPORT_BASE;

        ProtocolConnectorImpl(SERVICE_TYPE& svc,
                               const IpAddress& remoteAddr,
                               const IpAddress& localAddr) noexcept
            : Base(svc)
            , m_service(svc)
            , m_remoteAddr(remoteAddr)
            , m_localAddr(localAddr)
        {
        }

        // Ensure Close runs while the full derived object is intact
        virtual ~ProtocolConnectorImpl() noexcept override
        {
            this->Close();
        }

        // === CONNECTOR_BASE_INTERFACE Interface ===

        void Close() noexcept override
        {
            Base::Close();
        }

        [[nodiscard]] const IpAddress& getLocalAddr() const noexcept override
        {
            return m_localAddr;
        }

        // === StartConnect Implementation with SFINAE ===

        [[nodiscard]] std::int32_t StartConnect(std::uint32_t timeoutMs = 5000) noexcept override
        {
            return Base::Connect(m_remoteAddr.getIpAddr().c_str(), m_remoteAddr.getPort(), timeoutMs);
        }

    protected:
        // === Callbacks from base connector ===

        void OnConnectSucceeded(runtime::socket::handle_type handle) noexcept override
        {
            OnConnectSucceededSocket(handle);
        }

        void OnConnectSucceededSocket(runtime::socket::handle_type handle) noexcept override
        {
            Base::setTcpKeepAlive(runtime::socket::SocketView(handle));
            detail_protocol::DispatchOnConnectSucceed(m_service, static_cast<CONNECTOR_BASE_INTERFACE*>(this), handle);
        }

        void OnConnectFailed() noexcept override
        {
            m_service.OnConnectFailed(this);
        }

        // === Timer delegation to service ===

        std::int32_t setTimer(TimerHandler* h, std::uint32_t delay, std::uint32_t interval) noexcept override
        {
            return m_service.setTimer(h, delay, interval);
        }

        void CancelTimer(TimerHandler* h) noexcept override
        {
            m_service.CancelTimer(h);
        }

        SERVICE_TYPE& getService() noexcept { return m_service; }
        const SERVICE_TYPE& getService() const noexcept { return m_service; }

        // Helper for derived classes to access remote addr if needed
        const IpAddress& getRemoteAddrInternal() const noexcept { return m_remoteAddr; }

    private:
        SERVICE_TYPE& m_service;
        IpAddress m_remoteAddr;
        IpAddress m_localAddr;
    };
} // namespace runtime
