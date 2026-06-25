// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

/**
 * @file socket_acceptor_base.h
 * @brief Base class for SIO Acceptors
 */
#pragma once


#include "runtime_core/os/os_socket.h"

namespace runtime
{
    /**
     * @brief Base class for SIO Acceptors
     *
     * @tparam SERVICE_TYPE Service/Reactor type
     *
     * @details Implements common logic for SIO acceptors:
     *          - Lifecycle management (Close)
     *          - Error handling (HandleException)
     *          - Handler registration/unregistration
     *          - Common accept logic (HandleInput) using generic sockaddr_storage
     */
    template <typename SERVICE_TYPE>
    class SioAcceptorBase : public SERVICE_TYPE::ServiceHandler
    {
    public:
        using ReactorHandlerType = typename SERVICE_TYPE::ServiceHandler;

        explicit SioAcceptorBase(SERVICE_TYPE& service) noexcept;
        virtual ~SioAcceptorBase() noexcept;

        /**
         * @brief Stop listening and close socket
         */
        void Close() noexcept;

        /**
         * @brief Called when a new connection is accepted
         * @param handle The accepted socket handle
         * @note Pure virtual - must be implemented by derived class
         */
        virtual void OnAccepted(runtime::socket::handle_type handle) noexcept = 0;

        virtual void OnAcceptedSocket(runtime::socket::handle_type handle) noexcept;

        /**
         * @brief Optional: Called after accept to configure the socket
         * @param handle The accepted socket handle
         */
        virtual void OnTcpAccept(runtime::socket::handle_type handle) noexcept;
        virtual void OnTcpAccept(runtime::socket::SocketView socket) noexcept;

        SERVICE_TYPE& getService() const noexcept { return m_service; }

    protected:
        SERVICE_TYPE& m_service;

        // Reactor event handlers
        void HandleInput() noexcept final;
        void HandleOutput() noexcept final;
        void HandleException() noexcept final;

    private:
        sockaddr_storage m_clientAddr{};
        socklen_t m_addrLen{sizeof(sockaddr_storage)};
    };
} // namespace runtime

#include "runtime_core/connection/acceptor/socket_acceptor_base.inl"
