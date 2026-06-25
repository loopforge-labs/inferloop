// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once


#include "runtime_core/os/os_socket.h"
#include "runtime_core/timer/timer_handler.h"
#include "runtime_core/container/runtime_string.h"

namespace runtime
{
    template <typename SERVICE_TYPE>
    class SioConnectorBase : public SERVICE_TYPE::ServiceHandler, public TimerHandler
    {
    public:
        using ReactorHandlerType = typename SERVICE_TYPE::ServiceHandler;

        explicit SioConnectorBase(SERVICE_TYPE& service, runtime::socket::handle_type h = RUNTIME_CORE_INVALID_HANDLE) noexcept;
        virtual ~SioConnectorBase() noexcept;

        void Close() noexcept;

        virtual void OnConnectSucceeded(runtime::socket::handle_type handle) noexcept = 0;
        virtual void OnConnectSucceededSocket(runtime::socket::handle_type handle) noexcept;
        virtual void OnConnectFailed() noexcept = 0;

        virtual std::int32_t RegisterHandler(ReactorHandlerType* handler, runtime::socket::react_mask_t mask) noexcept;
        virtual std::int32_t UnregisterHandler(ReactorHandlerType* handler, runtime::socket::react_mask_t mask) noexcept;
        virtual std::int32_t setTimer(TimerHandler* h, std::uint32_t delay, std::uint32_t interval) noexcept = 0;
        virtual void CancelTimer(TimerHandler* h) noexcept = 0;

        SERVICE_TYPE& getService() const noexcept { return m_service; }

    protected:
        SERVICE_TYPE& m_service;

    private:
        void HandleInput() noexcept final;
        void HandleOutput() noexcept final;
        void HandleException() noexcept final;
        void OnTimer() noexcept final;
    };
}

#include "runtime_core/connection/connector/socket_connector_base.inl"
