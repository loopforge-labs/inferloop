// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <map>

#include "runtime_core/comm_def.h"

#include "runtime_core/export.h"

#include "runtime_core/log.h"
#include "runtime_core/allocator.h"
#include "runtime_core/protocol/channel/channel_tcp_connector.h"
#include "runtime_core/protocol/channel/channel_client_handler.h"
#include "runtime_core/protocol/channel/channel_service.h"
#include "runtime_core/protocol/channel/channel_connector_base.h"
#include "runtime_core/timer/timer_handler.h"

namespace runtime
{
    class RUNTIME_CORE_EXPORT ChannelClientService : public ChannelService
    {
        static constexpr std::size_t kMaxCachedMsgCount = 4096;
        static constexpr std::uint32_t kReconnectTimeValueSeconds = 3;

        class RUNTIME_CORE_EXPORT ReconnectTimerHandler final : public TimerHandler
        {
        public:
            ReconnectTimerHandler(ChannelClientService& rChannelClientService, const IpAddress& remoteAddr, const IpAddress& localAddr, std::uint32_t handleID, PROT_TYPE protType) noexcept;

            void OnTimer() noexcept override;

            ChannelClientService& m_rChannelClientService;
            IpAddress m_remoteAddr;
            IpAddress m_localAddr;
            const std::uint32_t m_handleID;
            const PROT_TYPE m_protType;
        };

    public:
        ChannelClientService() noexcept;

        std::int32_t OnExit() noexcept override;

        void OnTimeout(ReconnectTimerHandler* reconnectTimerHandler) noexcept;

        // Interface for ConnectorService concept
        void OnConnectSucceed(ProtocolChannelConnectorBase* connector, runtime::socket::handle_type handle) noexcept;
        void OnConnectSucceedSocket(ProtocolChannelConnectorBase* connector, runtime::socket::handle_type handle) noexcept;
        void OnConnectFailed(ProtocolChannelConnectorBase* connector) noexcept;

        template <typename HANDLER_TYPE>
        void OnClientNetworkError(HANDLER_TYPE* channelClientHandler) noexcept;

        void ReconnectImmediately(std::uint32_t handleID) noexcept;

    protected:
        [[nodiscard]] std::int32_t DoConnect(IpAddress& rRemoteAddr, IpAddress* localAddr, std::uint32_t handleID, PROT_TYPE protType) noexcept;
        [[nodiscard]] std::int32_t DoConnect(IpAddress& rRemoteAddr, std::uint32_t handleID, PROT_TYPE protType) noexcept;
        [[nodiscard]] std::int32_t DoConnect(IpAddress& rRemoteAddr, PROT_TYPE protType) noexcept;

        [[nodiscard]] std::int32_t DoConnect(IpAddress& rRemoteAddr, IpAddress* localAddr, std::uint32_t handleID, bool setTcpKeepAlive) noexcept;
        [[nodiscard]] std::int32_t DoConnect(IpAddress& rRemoteAddr, std::uint32_t handleID, bool setTcpKeepAlive) noexcept;
        [[nodiscard]] std::int32_t DoConnect(IpAddress& rRemoteAddr, bool setTcpKeepAlive) noexcept;

        void CancelConnect(const IpAddress& ipAddr) noexcept;
        // Renamed from DisClientConnect for consistency
        void DisconnectByHandleID(std::uint32_t handleID) noexcept;

        virtual std::int32_t OnConnectFailedNotify(const IpAddress& remoteAddr, std::uint32_t handleID) noexcept;

        /**
         * @brief Called when TCP connection is established (socket ready).
         *
         * Derived classes (gateway, etc.) MUST override this to:
         * 1. Create their handler using CreateClientServiceHandler() helper.
         * 2. Register handler and set socket options.
         * 3. Perform protocol-specific initialization.
         *
         * @return true on success (handler created), false on failure.
         */
        virtual bool OnChannelConnected(runtime::socket::handle_type handle, std::uint32_t handleID, const IpAddress& rRemoteAddr, const IpAddress& localAddr, PROT_TYPE protType) noexcept;

        void setReconnectTimeValue(std::uint32_t reconnectTimeValue) noexcept;

    private:
        friend class ChannelTcpConnector<ChannelClientService>;

        std::int32_t DoConnect(IpAddress& rRemoteAddr, IpAddress* localAddr, std::uint32_t handleID, PROT_TYPE protType, bool setTcpKeepAlive) noexcept;
        void DoReconnect(ProtocolChannelConnectorBase* connector) noexcept;

        static void ReleaseConnectorNoErase(ProtocolChannelConnectorBase* connector) noexcept;
        void ReleaseConnector(ProtocolChannelConnectorBase* connector) noexcept;

        // Extract common reconnection logic
        void ExecuteReconnect(ReconnectTimerHandler* handler) noexcept;

        using channel_connector_map_type = std::map<std::uint32_t, ProtocolChannelConnectorBase*>;
        using channel_reconnect_timer_handler_map_type = std::map<std::uint32_t, ReconnectTimerHandler*>;

        channel_connector_map_type m_channelConnectorMap;
        channel_reconnect_timer_handler_map_type m_reconnectTimerHandlerMap;
        std::uint32_t m_reconnectTimeValue;
    };
} // namespace runtime
#include "runtime_core/protocol/channel/channel_client_service.inl"
