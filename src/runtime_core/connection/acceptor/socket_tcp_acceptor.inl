// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/log.h"

/**
 * @file socket_tcp_acceptor.inl
 * @brief Template implementation for SioTcpAcceptor
 */

namespace runtime
{
    template <typename SERVICE_TYPE>
    SioTcpAcceptor<SERVICE_TYPE>::SioTcpAcceptor(SERVICE_TYPE& service) noexcept
        : SioAcceptorBase<SERVICE_TYPE>(service)
    {
    }

    template <typename SERVICE_TYPE>
    SioTcpAcceptor<SERVICE_TYPE>::~SioTcpAcceptor() noexcept
    {
    }

    template <typename SERVICE_TYPE>
    std::int32_t SioTcpAcceptor<SERVICE_TYPE>::Open(const RuntimeString& ipAddr, std::uint16_t port) noexcept
    {
        if (this->getSocketView().isValid())
        {
            RUNTIME_CORE_RUN_WARNING_LOG("Acceptor already open");
            return -1;
        }

        const runtime::socket::handle_type handle = runtime::socket::openTcpListener(ipAddr.c_str(), port);
        if (handle == RUNTIME_CORE_INVALID_HANDLE)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to init TCP listener on {}:{}", ipAddr.c_str(), port);
            return -1;
        }

        this->adoptSocket(handle);

        // Register the listener for accept readiness in the retained reactor path.
        if (this->getService().RegisterHandler(this, runtime::socket::kAcceptMask) != 0)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to register acceptor handler");
            this->closeHandle();
            return -1;
        }

        return 0;
    }

    template <typename SERVICE_TYPE>
    void SioTcpAcceptor<SERVICE_TYPE>::setTcpKeepAlive(runtime::socket::handle_type handle) noexcept
    {
        runtime::socket::setTcpKeepAlive(handle);
    }

    template <typename SERVICE_TYPE>
    void SioTcpAcceptor<SERVICE_TYPE>::setTcpKeepAlive(const runtime::socket::SocketView socket) noexcept
    {
        setTcpKeepAlive(socket.getHandle());
    }

} // namespace runtime
