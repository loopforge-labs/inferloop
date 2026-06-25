// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cassert>
#include "runtime_core/log.h"
#include "runtime_core/protocol/http/http_synch_acceptor.h"
#include "runtime_core/protocol/http/http_service_factory.h"


namespace
{
    class CHttpAcceptorFactory final : public runtime::IServiceFactory
    {
    public:
        explicit CHttpAcceptorFactory(runtime::ServiceReactor* svc) noexcept
            : m_pSvc(svc)
        {
        }

        runtime::ServiceReactor* CreateSvc() noexcept override { return m_pSvc; }

    private:
        runtime::ServiceReactor* m_pSvc;
    };
} // namespace

std::int32_t runtime::CHttpSyncAcceptor::Open(const RuntimeString& strIpAddr, const std::uint16_t nPortNo) noexcept
{
    m_strIpAddr = strIpAddr;
    m_nPortNo = nPortNo;

    CHttpAcceptorFactory factory(static_cast<runtime::ServiceReactor*>(this));
    if (runtime::RegisterAcceptorService(&factory))
    {
        return -1;
    }
    return 0;
}

std::int32_t runtime::CHttpSyncAcceptor::OnInit() noexcept
{
    if (runtime::ServiceReactor::OnInit())
    {
        return -1;
    }

    assert(!m_pAcceptor);
    m_pAcceptor.reset(new (std::nothrow) CHttpAcceptor<CHttpSyncAcceptor>(*this));
    if (RUNTIME_CORE_UNLIKELY(!m_pAcceptor))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to allocate HTTP acceptor");
        return -1;
    }

    if (m_pAcceptor->Open(m_strIpAddr, m_nPortNo))
    {
        RUNTIME_CORE_RUN_WARNING_LOG("HTTP acceptor open failed on {}:{}", m_strIpAddr.c_str(), m_nPortNo);
        m_pAcceptor.reset();
        return -1;
    }

    return 0;
}

std::int32_t runtime::CHttpSyncAcceptor::OnExit() noexcept
{
    if (m_pAcceptor)
    {
        m_pAcceptor->Close();
        m_pAcceptor.reset();
    }

    return runtime::ServiceReactor::OnExit();
}

void runtime::CHttpSyncAcceptor::OnAccept(runtime::socket::handle_type handle) noexcept
{
    OnAcceptSocket(runtime::socket::UniqueSocket(handle));
}

void runtime::CHttpSyncAcceptor::OnAcceptSocket(runtime::socket::UniqueSocket&& socket) noexcept
{
#if CPP_STANDARD >= 20
    runtime::CAcceptNewHttpRequestMsg msg = {.m_nPortNo = m_nPortNo};
#else
    runtime::CAcceptNewHttpRequestMsg msg;
    msg.m_nPortNo = m_nPortNo;
#endif
    msg.AdoptSocket(std::move(socket));

    if (this->SendMsg(msg, runtime::MessageAddress(m_nTaskType, m_nTaskID)))
    {
        RUNTIME_CORE_RUN_WARNING_LOG("send socket handle to http dispatcher failed");
    }
    else
    {
        static_cast<void>(msg.ReleaseHandle());
    }
}
