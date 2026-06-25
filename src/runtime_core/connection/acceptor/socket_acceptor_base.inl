// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/log.h"

/**
 * @file socket_acceptor_base.inl
 * @brief Implementation of SIO Acceptor Base Class
 */

namespace runtime
{
    template <typename SERVICE_TYPE>
    SioAcceptorBase<SERVICE_TYPE>::SioAcceptorBase(SERVICE_TYPE& service) noexcept
        : SERVICE_TYPE::ServiceHandler()
        , m_service(service)
    {
    }

    template <typename SERVICE_TYPE>
    SioAcceptorBase<SERVICE_TYPE>::~SioAcceptorBase() noexcept
    {
        if (this->getSocketView().isValid())
        {
            Close();
        }
    }

    template <typename SERVICE_TYPE>
    void SioAcceptorBase<SERVICE_TYPE>::Close() noexcept
    {
        if (this->getSocketView().isValid())
        {
            m_service.UnregisterHandler(this, runtime::socket::kAllEventsMask);
            this->closeHandle();
        }
    }

    template <typename SERVICE_TYPE>
    void SioAcceptorBase<SERVICE_TYPE>::OnTcpAccept([[maybe_unused]] runtime::socket::handle_type handle) noexcept
    {
        // Default: no-op
    }

    template <typename SERVICE_TYPE>
    void SioAcceptorBase<SERVICE_TYPE>::OnTcpAccept([[maybe_unused]] const runtime::socket::SocketView socket) noexcept
    {
        OnTcpAccept(socket.getHandle());
    }

    template <typename SERVICE_TYPE>
    void SioAcceptorBase<SERVICE_TYPE>::OnAcceptedSocket(const runtime::socket::handle_type handle) noexcept
    {
        OnAccepted(handle);
    }

    template <typename SERVICE_TYPE>
    void SioAcceptorBase<SERVICE_TYPE>::HandleInput() noexcept
    {
        m_addrLen = sizeof(sockaddr_storage);
        const runtime::socket::handle_type clientHandle = runtime::socket::Accept(
            this->nativeHandle(),
            reinterpret_cast<sockaddr*>(&m_clientAddr),
            &m_addrLen
        );

        if (RUNTIME_CORE_LIKELY(clientHandle != RUNTIME_CORE_INVALID_HANDLE))
        {
            OnTcpAccept(runtime::socket::SocketView(clientHandle));
            OnAcceptedSocket(clientHandle);
        }
        else
        {
            RUNTIME_CORE_RUN_WARNING_LOG("Accept failed, errno: {}", runtime::socket::getLastError());
        }
    }

    template <typename SERVICE_TYPE>
    void SioAcceptorBase<SERVICE_TYPE>::HandleOutput() noexcept
    {
        RUNTIME_CORE_RUN_WARNING_LOG("HandleOutput called unexpectedly on acceptor");
    }

    template <typename SERVICE_TYPE>
    void SioAcceptorBase<SERVICE_TYPE>::HandleException() noexcept
    {
        RUNTIME_CORE_RUN_WARNING_LOG("HandleException on acceptor");
        Close();
    }

} // namespace runtime
