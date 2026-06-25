// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/export.h"

#include "runtime_core/protocol/http/http_handler_base.h"
#include "runtime_core/reactor/epoll_reactor.h"
#include "runtime_core/reactor/service_reactor.h"
#include "runtime_core/reactor/socket_reactor_handler.h"
#include "runtime_core/protocol/http/handle_stream/i_handle_stream.h"

namespace runtime
{
    /**
     * CHttpSioHandler* Epoll-based I/O adapter for CHttpHandlerBase.
     * - Owns IHandleStream* (TCP/SSL)
     * - Reads bytes into base buffer and triggers protocol parsing
     * - Implements actual send via DoActualSend
     */
    class RUNTIME_CORE_EXPORT CHttpSioHandler : public CHttpHandlerBase, public runtime::EpollReactor::EpollHandler
    {
    public:
        explicit CHttpSioHandler(IHandleStream* pHandleStream) noexcept;
        ~CHttpSioHandler() noexcept override;

        // Register/unregister via service (service should not call reactor directly)
        [[nodiscard]] std::int32_t RegisterHandler(runtime::ServiceReactor& service, runtime::socket::react_mask_t nMask) noexcept;
        std::int32_t UnregisterHandler(runtime::ServiceReactor& service, runtime::socket::react_mask_t nMask) noexcept;

        void HandleInput() noexcept override final;
        void HandleOutput() noexcept override final;

        // Socket utilities
        void SetTcpKeepAlive() noexcept;
        void CloseSocket(runtime::socket::CloseMode mode = runtime::socket::CloseMode::Immediate) noexcept;

    protected:
        // Protocol error callback from base
        void OnProcError() noexcept override; // default: close socket

        // Actual send primitive required by base's SendSdpHttpHandlerMessage
        runtime::socket::s_size_t DoActualSend(const char* pData, std::size_t nLen) noexcept override;

        // Optional I/O callbacks used by SIO layer
        virtual void OnReadError() noexcept
        {
        }
        virtual void OnSendError() noexcept
        {
        }
        virtual void OnFinishSend() noexcept
        {
        }

    private:
        // One-shot read; returns 0 on success-path (bytes handled), 1 if would block, -1 on error
        std::int32_t ReadOnce() noexcept;

    private:
        IHandleStream* m_pHandleStream;
        bool m_bTcpKeepAlive;
    };
} // namespace runtime
