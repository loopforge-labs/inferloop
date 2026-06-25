// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

/**
 * @file http_acceptor.h
 * @brief HTTP Acceptor — thin wrapper around SioTcpAcceptor for the HTTP stack.
 */

#include "runtime_core/connection/acceptor/socket_tcp_acceptor.h"
#include "runtime_core/protocol/http/http_types.h"

namespace runtime
{
    /**
     * @brief HTTP Acceptor template (TCP only)
     *
     * @tparam SERVICE_TYPE Must provide SioTcpAcceptor<SERVICE_TYPE> and
     *         an `OnAccept(handle_type)` callback.
     */
    template <typename SERVICE_TYPE>
    class CHttpAcceptor : public runtime::SioTcpAcceptor<SERVICE_TYPE>
    {
        using Base = runtime::SioTcpAcceptor<SERVICE_TYPE>;

    public:
        explicit CHttpAcceptor(SERVICE_TYPE& svc) noexcept
            : Base(svc)
            , m_service(svc)
        {
        }

        ~CHttpAcceptor() noexcept override = default;

        std::int32_t Open(const RuntimeString& strAddr, std::uint16_t nPort) noexcept
        {
            m_nPortNo = nPort;
            return Base::Open(strAddr, nPort);
        }

        void Close() noexcept { Base::Close(); }

        [[nodiscard]] std::uint16_t GetPortNo() const noexcept { return m_nPortNo; }

    protected:
        void OnAccepted(runtime::socket::handle_type handle) noexcept override
        {
            m_service.OnAccept(handle);
        }

    private:
        SERVICE_TYPE& m_service;
        std::uint16_t m_nPortNo{0};
    };

} // namespace runtime
