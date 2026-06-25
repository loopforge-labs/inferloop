// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/log.h"

namespace runtime
{
    template <typename SERVICE_TYPE>
    SioTcpConnector<SERVICE_TYPE>::SioTcpConnector(SERVICE_TYPE& service, runtime::socket::handle_type h) noexcept
        : SioConnectorBase<SERVICE_TYPE>(service, h)
    {
    }

    template <typename SERVICE_TYPE>
    SioTcpConnector<SERVICE_TYPE>::~SioTcpConnector() noexcept = default;

    template <typename SERVICE_TYPE>
    std::int32_t SioTcpConnector<SERVICE_TYPE>::Connect(const char* host, std::uint16_t port, std::uint32_t timeoutMs) noexcept
    {
        return Connect(host, port, nullptr, 0, timeoutMs);
    }

    template <typename SERVICE_TYPE>
    std::int32_t SioTcpConnector<SERVICE_TYPE>::Connect(const char* host, std::uint16_t port, const char* localIp, std::uint16_t localPort, std::uint32_t timeoutMs) noexcept
    {
        if (this->getSocketView())
        {
            RUNTIME_CORE_RUN_WARNING_LOG("Connection already in progress or connected");
            return -1;
        }

        sockaddr_in addr{};
        if (!runtime::socket::parseIpv4Address(addr, host, port))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Invalid IP address: {}", host);
            return -1;
        }

        const runtime::socket::handle_type handle = runtime::socket::openTcpSocket();
        if (handle == RUNTIME_CORE_INVALID_HANDLE)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to open TCP socket");
            return -1;
        }

        if (localIp && *localIp)
        {
            sockaddr_in laddr{};
            if (runtime::socket::parseIpv4Address(laddr, localIp, localPort))
            {
                if (::bind(handle, reinterpret_cast<sockaddr*>(&laddr), sizeof(laddr)) != 0)
                {
                    RUNTIME_CORE_RUN_ERROR_LOG("Bind failed, localIp: {}", localIp);
                    runtime::socket::CloseSocket(handle);
                    return -1;
                }
            }
        }

        this->adoptSocket(handle);
        const runtime::socket::SocketView socketView = this->getSocketView();

        if (runtime::socket::setFlags(socketView.getHandle(), RUNTIME_CORE_NONBLOCK) != 0)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to set non-blocking mode");
            this->Close();
            return -1;
        }

        // Initiate non-blocking connect; accept the retained Linux "in progress" errors.
        if (::connect(socketView.getHandle(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0)
        {
            const auto err = runtime::socket::getLastError();
            if (err != EINPROGRESS && err != EWOULDBLOCK)
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Connect failed immediately, error: {}", err);
                this->Close();
                return -1;
            }

            // Connection in progress
            if (this->RegisterHandler(this, runtime::socket::kWriteMask) != 0)
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Failed to register handler");
                this->Close();
                return -1;
            }

            this->setTimer(this, timeoutMs, 0);
            return 0;
        }

        // Connected immediately. Transfer socket ownership to the success
        // callback just like the async HandleOutput() path does.
        this->OnConnectSucceededSocket(this->releaseSocket());
        return 0;
    }

    template <typename SERVICE_TYPE>
    void SioTcpConnector<SERVICE_TYPE>::setTcpKeepAlive(runtime::socket::handle_type handle) noexcept
    {
        runtime::socket::setTcpKeepAlive(handle);
    }

    template <typename SERVICE_TYPE>
    void SioTcpConnector<SERVICE_TYPE>::setTcpKeepAlive(const runtime::socket::SocketView socket) noexcept
    {
        setTcpKeepAlive(socket.getHandle());
    }
}
