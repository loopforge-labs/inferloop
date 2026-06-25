// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <memory>
#include <new>

#include "runtime_core/export.h"
#include "runtime_core/reactor/service_reactor.h"
#include "runtime_core/protocol/http/http_acceptor.h"
#include "runtime_core/protocol/http/http_common.h"

typedef struct ssl_ctx_st SSL_CTX;

namespace runtime
{
    /**
     * HTTPS synchronous acceptor service.
     *
     * Owns a TCP acceptor, creates an SSL object per accepted socket, and
     * forwards socket+SSL to CServerHttpDispatcher via CNewHttpsReqMsg.
     */
    class RUNTIME_CORE_EXPORT CHttpsSyncAcceptor final : public runtime::ServiceReactor
    {
    public:
        CHttpsSyncAcceptor() noexcept = default;
        ~CHttpsSyncAcceptor() noexcept override = default;

        std::int32_t Open(const RuntimeString& strIpAddr, std::uint16_t nPortNo) noexcept;

        void SetTaskType(std::uint16_t nTaskType) noexcept { m_nTaskType = nTaskType; }
        void SetTaskID(std::uint16_t nTaskID) noexcept { m_nTaskID = nTaskID; }

        void SetCertificateFiles(RuntimeString certFile,
                                 RuntimeString keyFile,
                                 RuntimeString caFile) noexcept;

        void OnAccept(runtime::socket::handle_type handle) noexcept;
        void OnAcceptSocket(runtime::socket::UniqueSocket&& socket) noexcept;

        ServiceReactor::ChannelHandler* AllocateChannelServiceHandler() noexcept override
        {
            return new (std::nothrow) ServiceReactor::ChannelServiceHandler<CHttpsSyncAcceptor>(
                this->getChannelHandler(), *this, *this);
        }

    protected:
        std::int32_t OnInit() noexcept override;
        std::int32_t OnExit() noexcept override;

    private:
        struct SslCtxDeleter
        {
            void operator()(SSL_CTX* ctx) const noexcept;
        };

        [[nodiscard]] std::int32_t InitSslContext() noexcept;
        void FillDefaultCertificateFiles() noexcept;

        RuntimeString m_strIpAddr;
        std::uint16_t m_nPortNo{0};
        std::uint16_t m_nTaskType{EN_SERVER_HTTP_DISPATCHER_TYPE};
        std::uint16_t m_nTaskID{runtime::kInvalidId};

        RuntimeString m_certFile;
        RuntimeString m_keyFile;
        RuntimeString m_caFile;

        std::unique_ptr<SSL_CTX, SslCtxDeleter> m_sslCtx;
        std::unique_ptr<runtime::CHttpAcceptor<CHttpsSyncAcceptor>> m_pAcceptor;
    };
} // namespace runtime
