// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <new>

#include "runtime_core/export.h"

#include "runtime_core/reactor/service_reactor.h"
#include "runtime_core/reactor/reactor_handler.h"
#include "runtime_core/protocol/http/http_acceptor.h"
#include "runtime_core/protocol/http/http_common.h"

namespace runtime
{
    /**
     * @brief HTTP synchronous acceptor service (TCP only)
     *
     * Owns a TCP acceptor and forwards accepted handles to target task via
     * CAcceptNewHttpRequestMsg.
     */
    class RUNTIME_CORE_EXPORT CHttpSyncAcceptor final : public runtime::ServiceReactor
    {
    public:
        CHttpSyncAcceptor() = default;
        ~CHttpSyncAcceptor() noexcept override = default;

        std::int32_t Open(const RuntimeString& strIpAddr, std::uint16_t nPortNo) noexcept;

        void SetTaskType(std::uint16_t nTaskType) noexcept { m_nTaskType = nTaskType; }
        void SetTaskID(std::uint16_t nTaskID) noexcept { m_nTaskID = nTaskID; }

        void OnAccept(runtime::socket::handle_type handle) noexcept;
        void OnAcceptSocket(runtime::socket::UniqueSocket&& socket) noexcept;

        ServiceReactor::ChannelHandler* AllocateChannelServiceHandler() noexcept override
        {
            return new (std::nothrow) ServiceReactor::ChannelServiceHandler<CHttpSyncAcceptor>(
                this->getChannelHandler(), *this, *this);
        }

    protected:
        std::int32_t OnInit() noexcept override;
        std::int32_t OnExit() noexcept override;

    private:
        RuntimeString m_strIpAddr;
        std::uint16_t m_nPortNo{0};
        std::uint16_t m_nTaskType{EN_SERVER_HTTP_DISPATCHER_TYPE};
        std::uint16_t m_nTaskID{runtime::kInvalidId};
        std::unique_ptr<runtime::CHttpAcceptor<CHttpSyncAcceptor>> m_pAcceptor;
    };
} // namespace runtime
