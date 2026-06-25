// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

/**
 * @file socket_tcp_acceptor.h
 * @brief Template-based SIO TCP Acceptor for reactor pattern
 *
 * @details This acceptor uses synchronous I/O with non-blocking sockets
 *          and integrates with any SIO-based reactor (epoll, poll, kqueue, etc.)
 */
#pragma once

#include "runtime_core/connection/acceptor/socket_acceptor_base.h"
#include "runtime_core/container/runtime_string.h"

namespace runtime
{
    /**
     * @brief SIO-based TCP Acceptor template
     *
     * @tparam SERVICE_TYPE Service/Reactor type
     *
     * @details
     * Usage pattern:
     * 1. Derive from SioTcpAcceptor<YourReactor>
     * 2. Implement OnAccepted(handle) callback
     * 3. Call Open(ip, port) to start listening
     * 4. Close() when done
     */
    template <typename SERVICE_TYPE>
    class SioTcpAcceptor : public SioAcceptorBase<SERVICE_TYPE>
    {
    public:
        using ReactorHandlerType = typename SERVICE_TYPE::ServiceHandler;

        explicit SioTcpAcceptor(SERVICE_TYPE& service) noexcept;
        virtual ~SioTcpAcceptor() noexcept;

        /**
         * @brief Start listening on specified address and port
         * @param ipAddr IP address to bind (empty or "0.0.0.0" for any)
         * @param port Port number to listen on
         * @return 0 on success, -1 on failure
         */
        [[nodiscard]] std::int32_t Open(const RuntimeString& ipAddr, std::uint16_t port) noexcept;

        /**
         * @brief Set TCP Keep-Alive options
         * @param handle The socket handle
         */
        void setTcpKeepAlive(runtime::socket::handle_type handle) noexcept;
        void setTcpKeepAlive(runtime::socket::SocketView socket) noexcept;
    };
} // namespace runtime

#include "runtime_core/connection/acceptor/socket_tcp_acceptor.inl"