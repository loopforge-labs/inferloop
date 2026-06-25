// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/connection/connector/socket_connector_base.h"

namespace runtime
{
    template <typename SERVICE_TYPE>
    class SioTcpConnector : public SioConnectorBase<SERVICE_TYPE>
    {
    public:
        using BaseType = SioConnectorBase<SERVICE_TYPE>;
        using ReactorHandlerType = typename SERVICE_TYPE::ServiceHandler;

        explicit SioTcpConnector(SERVICE_TYPE& service, runtime::socket::handle_type h = RUNTIME_CORE_INVALID_HANDLE) noexcept;
        virtual ~SioTcpConnector() noexcept;

        [[nodiscard]] std::int32_t Connect(const char* host, std::uint16_t port, std::uint32_t timeoutMs = 5000) noexcept;
        [[nodiscard]] std::int32_t Connect(const char* host, std::uint16_t port, const char* localIp, std::uint16_t localPort, std::uint32_t timeoutMs = 5000) noexcept;

        /**
         * @brief Set TCP Keep-Alive options
         * @param handle The socket handle
         */
        void setTcpKeepAlive(runtime::socket::handle_type handle) noexcept;
        void setTcpKeepAlive(runtime::socket::SocketView socket) noexcept;
    };
}

#include "runtime_core/connection/connector/socket_tcp_connector.inl"
