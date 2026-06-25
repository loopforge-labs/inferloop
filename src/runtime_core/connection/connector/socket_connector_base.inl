// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/log.h"

namespace runtime
{
    template <typename SERVICE_TYPE>
    SioConnectorBase<SERVICE_TYPE>::SioConnectorBase(SERVICE_TYPE& service, runtime::socket::handle_type h) noexcept
        : SERVICE_TYPE::ServiceHandler(h)
        , m_service(service)
    {
    }

    template <typename SERVICE_TYPE>
    std::int32_t SioConnectorBase<SERVICE_TYPE>::RegisterHandler(ReactorHandlerType* handler, runtime::socket::react_mask_t mask) noexcept
    {
        return m_service.RegisterHandler(handler, mask);
    }

    template <typename SERVICE_TYPE>
    std::int32_t SioConnectorBase<SERVICE_TYPE>::UnregisterHandler(ReactorHandlerType* handler, runtime::socket::react_mask_t mask) noexcept
    {
        return m_service.UnregisterHandler(handler, mask);
    }

    template <typename SERVICE_TYPE>
    SioConnectorBase<SERVICE_TYPE>::~SioConnectorBase() noexcept = default;

    template <typename SERVICE_TYPE>
    void SioConnectorBase<SERVICE_TYPE>::OnConnectSucceededSocket(const runtime::socket::handle_type handle) noexcept
    {
        OnConnectSucceeded(handle);
    }

    template <typename SERVICE_TYPE>
    void SioConnectorBase<SERVICE_TYPE>::Close() noexcept
    {
        if (this->isValidTimerHandler())
        {
            CancelTimer(this);
        }

        const runtime::socket::SocketView socket = this->getSocketView();
        if (socket)
        {
            UnregisterHandler(this, runtime::socket::kAllEventsMask);
            this->closeHandle();
        }
    }

    template <typename SERVICE_TYPE>
    void SioConnectorBase<SERVICE_TYPE>::HandleInput() noexcept
    {
        RUNTIME_CORE_RUN_WARNING_LOG("HandleInput called unexpectedly on connector");
    }

    template <typename SERVICE_TYPE>
    void SioConnectorBase<SERVICE_TYPE>::HandleOutput() noexcept
    {
        const runtime::socket::SocketView socket = this->getSocketView();
        if (!socket)
        {
            return;
        }

        if (this->isValidTimerHandler())
        {
            CancelTimer(this);
        }

        // Check connection status
        int error = 0;
        socklen_t len = static_cast<socklen_t>(sizeof(error));
        if (getsockopt(socket.getHandle(), SOL_SOCKET, SO_ERROR, &error, &len) < 0)
        {
            RUNTIME_CORE_RUN_WARNING_LOG("Async connect failed (getsockopt), error: {}", runtime::socket::getLastError());
            UnregisterHandler(this, runtime::socket::kAllEventsMask);
            this->closeHandle();
            this->OnConnectFailed();
            return;
        }

        if (error == EINPROGRESS || error == EALREADY || error == EWOULDBLOCK)
        {
            // Still in progress; wait for next writable event
            return;
        }

        if (error != 0)
        {
            RUNTIME_CORE_RUN_WARNING_LOG("Async connect failed, error: {}", error);
            UnregisterHandler(this, runtime::socket::kAllEventsMask);
            this->closeHandle();
            this->OnConnectFailed();
            return;
        }

        UnregisterHandler(this, runtime::socket::kAllEventsMask);
        // We don't close the socket here, we pass it to success callback
        // The handler handle is set to invalid because ownership is transferred
        this->OnConnectSucceededSocket(this->releaseSocket());
    }

    template <typename SERVICE_TYPE>
    void SioConnectorBase<SERVICE_TYPE>::HandleException() noexcept
    {
        RUNTIME_CORE_RUN_WARNING_LOG("HandleException on connector");
        this->Close();
        this->OnConnectFailed();
    }

    template <typename SERVICE_TYPE>
    void SioConnectorBase<SERVICE_TYPE>::OnTimer() noexcept
    {
        RUNTIME_CORE_RUN_WARNING_LOG("Connection timed out");
        this->Close();
        this->OnConnectFailed();
    }
}
