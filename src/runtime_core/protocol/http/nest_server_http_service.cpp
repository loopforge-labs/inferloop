// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cassert>
#include "runtime_core/log.h"
#include <cstring>
#include "runtime_core/protocol/http/server_http_handler.h"
#include "runtime_core/protocol/http/nest_server_http_service.h"

runtime::CServerUrlInfo& runtime::CServerUrlInfo::operator=(const CServerUrlInfo& rServerUrlInfo) noexcept
{
    if (this != &rServerUrlInfo)
    {
        m_sUrl = rServerUrlInfo.m_sUrl;
        m_pUrlProc = rServerUrlInfo.m_pUrlProc;
    }

    return *this;
}

runtime::CNestServerHttpService::CNestServerHttpService() noexcept
    : m_pServerHttpHandler(nullptr)
    , m_pServerHttpDispatcher(nullptr)
    , m_nSessionID(0)
    , m_nTimeoutValue(EN_TIME_OUT_VALUE)
    , m_nPortNo(0)
    , m_bNotSendResponseDirect(true)
{
}

std::int32_t runtime::CNestServerHttpService::OnExit() noexcept
{
    for (const auto& it : m_mapReceiverHandler)
    {
        ReleaseHandler(it.second);
    }

    if (m_pServerHttpDispatcher)
    {
        m_pServerHttpDispatcher->UnRegisterService(this);
        m_pServerHttpDispatcher = nullptr;
    }

    return runtime::ServiceReactor::OnExit();
}

runtime::ServiceReactor::ChannelHandler* runtime::CNestServerHttpService::AllocateChannelServiceHandler() noexcept
{
    return new (std::nothrow) ServiceReactor::ChannelServiceHandler<CNestServerHttpService>(
        this->getChannelHandler(), *this, *this);
}

void runtime::CNestServerHttpService::ReleaseHandler(CServerHttpHandler* pServerHttpHandler, runtime::socket::CloseMode mode) noexcept
{
    CancelTimer(pServerHttpHandler);

    if (pServerHttpHandler->getSocketView().isValid())
    {
        pServerHttpHandler->UnregisterHandler(*this, runtime::socket::kAllEventsMask);
        pServerHttpHandler->CloseSocket(mode);
    }

    delete pServerHttpHandler;
}

std::int32_t runtime::CNestServerHttpService::OnContHttpRequestNotWholeBody(CServerHttpHandler* pServerHttpHandler) noexcept
{
    std::int32_t nRes;

    m_pServerHttpHandler = pServerHttpHandler;

    switch (OnContHttpRequestNotWholeBodyImpl(pServerHttpHandler))
    {
        case HTTP_REQUEST_PROC_SUCCEED:
        {
            nRes = 0;
        }
        break;

        case HTTP_REQUEST_PROC_NOT_FINISH:
        {
            assert(pServerHttpHandler->isValidTimerHandler());
            nRes = 1;
        }
        break;

        case HTTP_REQUEST_PROC_FAILED:
        default:
        {
            if (true)
            {
                char strIpAddr[INET6_ADDRSTRLEN] = {};
                std::uint16_t nPort = 0;

                static_cast<void>(runtime::socket::getRemoteIpAddr(strIpAddr, nPort, pServerHttpHandler->getSocketView()));
                RUNTIME_CORE_RUN_ERROR_LOG("Failed to process request message ip:{} port:{} sessionId:{}",
                                 strIpAddr, nPort, pServerHttpHandler->GetSessionID());
            }

            nRes = -1;
        }
        break;
    }

    m_pServerHttpHandler = nullptr;

    return nRes;
}

std::int32_t runtime::CNestServerHttpService::DoHttpRequestProc(CServerHttpHandler* pServerHttpHandler, const EN_HTTP_REQUEST_PROC_ARGU argu) noexcept
{
    std::int32_t nRes = 0;

    m_pServerHttpHandler = pServerHttpHandler;
    if (!pServerHttpHandler->GetSessionID())
    {
        pServerHttpHandler->SetSessionID(AllocSessionID());
    }

    if (strncasecmp(pServerHttpHandler->GetServerHttpReqRef().GetHttpReqMethodRef().GetMethodNameRef().c_str(), DEF_OPTIONS_METHOD, RUNTIME_CORE_STR_LEN(DEF_OPTIONS_METHOD)))
    {
        m_mapReceiverHandler.insert(receiver_map_type::value_type(pServerHttpHandler->GetSessionID(), pServerHttpHandler));
        if (SetKeepAliveAttribute(pServerHttpHandler))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Set KeepAlive Attribute failed.");
            nRes = -1;
        }
        else
        {
            m_bNotSendResponseDirect = true;
            switch (argu)
            {
                case HAVE_WHOLE_BODY:
                {
                    nRes = OnHttpRequestImpl(pServerHttpHandler);
                }
                break;
                case HAVE_NOT_WHOLE_BODY:
                {
                    nRes = OnHttpRequestNotWholeBodyImpl(pServerHttpHandler);
                }
                break;
                case HAVE_NO_BODY:
                {
                    nRes = OnHttpRequestNoBodyImpl(pServerHttpHandler);
                }
                break;
                default:
                {
                    assert(false);
                    break;
                }
            }

            switch (nRes)
            {
                case HTTP_REQUEST_PROC_SUCCEED:
                {
                    if (m_bNotSendResponseDirect)
                    {
                        this->CancelTimer(pServerHttpHandler);
                        this->setTimer(pServerHttpHandler, GetTimeoutValue());
                    }

                    nRes = 0;
                }
                break;
                case HTTP_REQUEST_PROC_NOT_FINISH:
                {
                    assert(m_bNotSendResponseDirect);
                    nRes = 1;
                }
                break;
                case HTTP_REQUEST_PROC_FAILED:
                {
                    if (pServerHttpHandler->GetServerHttpReqRef().GetBodyRef().GetBuffer())
                    {
                        RUNTIME_CORE_RUN_ERROR_LOG("Failed to process request message: {}, session id:{}", pServerHttpHandler->GetServerHttpReqRef().GetBodyRef().GetBuffer(), pServerHttpHandler->GetSessionID());
                    }
                    else
                    {
                        RUNTIME_CORE_RUN_ERROR_LOG("Failed to process request message, session id:{}", pServerHttpHandler->GetSessionID());
                    }
                    nRes = -1;
                }
                break;
                default:
                {
                    RUNTIME_CORE_RUN_ERROR_LOG("Process can not reach here, please check it. return code:{}.", nRes);
                    assert(false);
                    nRes = -1;
                }
                break;
            }
        }

        if (nRes)
        {
            m_mapReceiverHandler.erase(pServerHttpHandler->GetSessionID());
        }
    }
    else
    {
        CHttpRsp rHttpRsp;

        rHttpRsp.GetHttpRspMethodRef().SetVersion(RUNTIME_CORE_STR_PARAM("HTTP/1.1"));
        rHttpRsp.GetHttpRspMethodRef().SetResultCode(202);

        RuntimeString str('*');
        rHttpRsp.PushKeyValue(RUNTIME_CORE_STR_PARAM("Access-Control-Allow-Origin"), str);

        str.Assign(RUNTIME_CORE_STR_PARAM("GET, POST, PUT, DELETE, OPTIONS"));
        rHttpRsp.PushKeyValue(RUNTIME_CORE_STR_PARAM("Access-Control-Allow-Methods"), str);
        rHttpRsp.PushKeyValue(RUNTIME_CORE_STR_PARAM("Access-Control-Request-Methods"), str);

        str.Assign(RUNTIME_CORE_STR_PARAM("Content-Type,X-Requested-With,token"));
        rHttpRsp.PushKeyValue(RUNTIME_CORE_STR_PARAM("Access-Control-Allow-Headers"), str);

        nRes = SendHttpNestResponse(rHttpRsp, pServerHttpHandler);
    }

    m_pServerHttpHandler = nullptr;

    return nRes;
}

std::int32_t runtime::CNestServerHttpService::OnHttpRequest(CServerHttpHandler* pServerHttpHandler) noexcept
{
    return DoHttpRequestProc(pServerHttpHandler, HAVE_WHOLE_BODY);
}

std::int32_t runtime::CNestServerHttpService::OnHttpRequestNotWholeBody(CServerHttpHandler* pServerHttpHandler) noexcept
{
    return DoHttpRequestProc(pServerHttpHandler, HAVE_NOT_WHOLE_BODY);
}

std::int32_t runtime::CNestServerHttpService::OnHttpRequestNoBody(CServerHttpHandler* pServerHttpHandler) noexcept
{
    return DoHttpRequestProc(pServerHttpHandler, HAVE_NO_BODY);
}

void runtime::CNestServerHttpService::OnHttpErrorImpl(CServerHttpHandler* pServerHttpHandler) noexcept
{
    m_mapReceiverHandler.erase(pServerHttpHandler->GetSessionID());
    ReleaseHandler(pServerHttpHandler);
}

void runtime::CNestServerHttpService::OnHttpProcErrorMsg(CServerHttpHandler* pServerHttpHandler) noexcept
{
    if (true)
    {
        char strIpAddr[INET6_ADDRSTRLEN] = {};
        std::uint16_t nPort = 0;
        const runtime::socket::SocketView socket = pServerHttpHandler->getSocketView();

        static_cast<void>(runtime::socket::getRemoteIpAddr(strIpAddr, nPort, socket));
        RUNTIME_CORE_RUN_ERROR_LOG("failed to process request message ip:{} port:{} sessionId:{}", strIpAddr, nPort, pServerHttpHandler->GetSessionID());
    }

    OnHttpErrorImpl(pServerHttpHandler);
}

void runtime::CNestServerHttpService::OnHttpReadErrorMsg(CServerHttpHandler* pServerHttpHandler) noexcept
{
    if (pServerHttpHandler->IsServiceProcessed())
    {
        OnHttpReadError(pServerHttpHandler);
    }
    else
    {
        if (true)
        {
            char strIpAddr[INET6_ADDRSTRLEN] = {};
            std::uint16_t nPort = 0;
            const runtime::socket::SocketView socket = pServerHttpHandler->getSocketView();

            static_cast<void>(runtime::socket::getRemoteIpAddr(strIpAddr, nPort, socket));
            RUNTIME_CORE_RUN_ERROR_LOG("failed to process request message ip:{} port:{} sessionId:{}", strIpAddr, nPort, pServerHttpHandler->GetSessionID());
        }
    }

    OnHttpErrorImpl(pServerHttpHandler);
}

void runtime::CNestServerHttpService::OnHttpReadError(CServerHttpHandler* pServerHttpHandler) noexcept
{
    if (true)
    {
        char strIpAddr[INET6_ADDRSTRLEN] = {};
        std::uint16_t nPort = 0;
        const runtime::socket::SocketView socket = pServerHttpHandler->getSocketView();

        static_cast<void>(runtime::socket::getRemoteIpAddr(strIpAddr, nPort, socket));
        RUNTIME_CORE_RUN_ERROR_LOG("failed to process request message ip:{} port:{} sessionId:{}", strIpAddr, nPort, pServerHttpHandler->GetSessionID());
    }
}

void runtime::CNestServerHttpService::OnHttpSendError(CServerHttpHandler* pServerHttpHandler) noexcept
{
    if (true)
    {
        char strIpAddr[INET6_ADDRSTRLEN] = {};
        std::uint16_t nPort = 0;
        const runtime::socket::SocketView socket = pServerHttpHandler->getSocketView();

        static_cast<void>(runtime::socket::getRemoteIpAddr(strIpAddr, nPort, socket));
        RUNTIME_CORE_RUN_ERROR_LOG("failed to process request message ip:{} port:{} sessionId:{}", strIpAddr, nPort, pServerHttpHandler->GetSessionID());
    }
}

void runtime::CNestServerHttpService::OnFinishSend(CServerHttpHandler* pServerHttpHandler) noexcept
{
    if (true)
    {
        char strIpAddr[INET6_ADDRSTRLEN] = {};
        std::uint16_t nPort = 0;
        const runtime::socket::SocketView socket = pServerHttpHandler->getSocketView();

        static_cast<void>(runtime::socket::getRemoteIpAddr(strIpAddr, nPort, socket));
    }
}

void runtime::CNestServerHttpService::Disconnect(const std::uint32_t nSessionID) noexcept
{
    if (CServerHttpHandler* pServerHttpHandler = GetServerHttpHandler(nSessionID))
    {
        m_mapReceiverHandler.erase(nSessionID);
        ReleaseHandler(pServerHttpHandler);
    }
}

void runtime::CNestServerHttpService::SendDummyHttpResponse(const std::uint32_t nSessionID) noexcept
{
    m_bNotSendResponseDirect = false;
    if (CServerHttpHandler* pServerHttpHandler = GetServerHttpHandler(nSessionID))
    {
        FinishSendProc(pServerHttpHandler);
    }
}

void runtime::CNestServerHttpService::SendHttpException(const std::uint32_t nSessionID, const std::uint32_t nResultCode) noexcept
{
    if (CServerHttpHandler* pServerHttpHandler = GetServerHttpHandler(nSessionID))
    {
        pServerHttpHandler->SendHttpException(nResultCode);
        m_mapReceiverHandler.erase(nSessionID);
        ReleaseHandler(pServerHttpHandler);
    }
}

void runtime::CNestServerHttpService::OnTimerOutMsg(CServerHttpHandler* pServerHttpHandler) noexcept
{
    if (true)
    {
        char strIpAddr[INET6_ADDRSTRLEN] = {};
        std::uint16_t nPort = 0;
        const runtime::socket::SocketView socket = pServerHttpHandler->getSocketView();

        static_cast<void>(runtime::socket::getRemoteIpAddr(strIpAddr, nPort, socket));
        RUNTIME_CORE_RUN_ERROR_LOG("failed to process request message ip:{} port:{} sessionId:{}", strIpAddr, nPort, pServerHttpHandler->GetSessionID());
    }

    if (pServerHttpHandler->IsServiceProcessed())
    {
        m_mapReceiverHandler.erase(pServerHttpHandler->GetSessionID());
        ReleaseHandler(pServerHttpHandler);
    }
    else
    {
        if (pServerHttpHandler->IsKeepAlive())
        {
            if (pServerHttpHandler->IsKeepAliveIdle())
            {
                m_mapReceiverHandler.erase(pServerHttpHandler->GetSessionID());
                ReleaseHandler(pServerHttpHandler);
            }
            else
            {
                OnHttpErrorImpl(pServerHttpHandler);
            }
        }
        else
        {
            OnHttpErrorImpl(pServerHttpHandler);
        }
    }
}

void runtime::CNestServerHttpService::OnHttpSendErrorMsg(CServerHttpHandler* pServerHttpHandler) noexcept
{
    if (pServerHttpHandler->IsServiceProcessed())
    {
        OnHttpSendError(pServerHttpHandler);
    }
    else
    {
        if (true)
        {
            char strIpAddr[INET6_ADDRSTRLEN] = {};
            std::uint16_t nPort = 0;
            const runtime::socket::SocketView socket = pServerHttpHandler->getSocketView();

            static_cast<void>(runtime::socket::getRemoteIpAddr(strIpAddr, nPort, socket));
            RUNTIME_CORE_RUN_ERROR_LOG("failed to process request message ip:{} port:{} sessionId:{}", strIpAddr, nPort, pServerHttpHandler->GetSessionID());
        }
    }

    m_mapReceiverHandler.erase(pServerHttpHandler->GetSessionID());
    ReleaseHandler(pServerHttpHandler);
}

void runtime::CNestServerHttpService::OnFinishSendMsg(CServerHttpHandler* pServerHttpHandler) noexcept
{
    pServerHttpHandler->UnregisterHandler(*this, runtime::socket::kWriteMask);

    if (pServerHttpHandler->IsSseActive() || pServerHttpHandler->HasPendingSseEvents())
    {
        while (pServerHttpHandler->HasPendingSseEvents())
        {
            const auto result = pServerHttpHandler->DrainOneSseEvent();
            if (result == CServerHttpHandler::SEND_MESSAGE_RESULT::SEND_MESSAGE_WAITING)
            {
                if (pServerHttpHandler->RegisterHandler(*this, runtime::socket::kWriteMask))
                {
                    RUNTIME_CORE_RUN_WARNING_LOG("Failed to re-register SSE handler for write operation");
                    OnHttpSendErrorMsg(pServerHttpHandler);
                    return;
                }
            }
            else if (result == CServerHttpHandler::SEND_MESSAGE_RESULT::SEND_MESSAGE_FAILED)
            {
                OnHttpSendErrorMsg(pServerHttpHandler);
            }
            else
            {
                continue;
            }
            return;
        }
        // No pending events but SSE active: wait for more PushSseEvent / EndSseStream
        if (!pServerHttpHandler->IsSseActive() && !pServerHttpHandler->HasPendingSseEvents())
        {
            FinishSendProc(pServerHttpHandler);
        }
        return;
    }

    FinishSendProc(pServerHttpHandler);
}

void runtime::CNestServerHttpService::FinishSendProc(CServerHttpHandler* pServerHttpHandler) noexcept
{
    if (pServerHttpHandler->IsServiceProcessed())
    {
        OnFinishSend(pServerHttpHandler);
    }

    if (pServerHttpHandler->IsKeepAlive())
    {
        this->CancelTimer(pServerHttpHandler);
        this->setTimer(pServerHttpHandler, EN_TIME_OUT_VALUE);

        pServerHttpHandler->Reset();
        pServerHttpHandler->SetKeepAliveIdle(true);
    }
    else
    {
        m_mapReceiverHandler.erase(pServerHttpHandler->GetSessionID());
        ReleaseHandler(pServerHttpHandler, runtime::socket::CloseMode::Graceful);
    }
}

std::int32_t runtime::CNestServerHttpService::SendHttpNestResponse(CHttpRsp& rHttpRsp, CServerHttpHandler* pServerHttpHandler) noexcept
{
    assert(pServerHttpHandler);
    if (!pServerHttpHandler)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Invalid server HTTP handler provided");
        return -1;
    }

    m_bNotSendResponseDirect = false;

    switch (pServerHttpHandler->SendHttpResponse(rHttpRsp))
    {
        case CServerHttpHandler::SEND_MESSAGE_RESULT::SEND_MESSAGE_SUCCEED:
        {
            FinishSendProc(pServerHttpHandler);
            return 0;
        }
        case CServerHttpHandler::SEND_MESSAGE_RESULT::SEND_MESSAGE_WAITING:
        {
            if (pServerHttpHandler->RegisterHandler(*this, runtime::socket::kWriteMask))
            {
                RUNTIME_CORE_RUN_WARNING_LOG("Failed to register handler for write operation");
                OnHttpSendErrorMsg(pServerHttpHandler);
                return -1;
            }

            // Reset timer for the pending operation
            this->CancelTimer(pServerHttpHandler);
            this->setTimer(pServerHttpHandler, GetTimeoutValue());
            return 0;
        }
        case CServerHttpHandler::SEND_MESSAGE_RESULT::SEND_MESSAGE_FAILED:
        {
            OnHttpSendErrorMsg(pServerHttpHandler);
            return -1;
        }
        default:
        {
            assert(false);
            OnHttpSendErrorMsg(pServerHttpHandler);
            return -1;
        }
    }
}

runtime::CServerHttpHandler* runtime::CNestServerHttpService::GetServerHttpHandler(const std::uint32_t nSessionID) noexcept
{
    const auto it = m_mapReceiverHandler.find(nSessionID);

    if (it == m_mapReceiverHandler.end())
    {
        return nullptr;
    }
    return it->second;
}

std::int32_t runtime::CNestServerHttpService::SetKeepAliveAttribute(CServerHttpHandler* pServerHttpHandler) noexcept
{
    if (pServerHttpHandler->IsKeepAlive())
    {
        if (!(pServerHttpHandler->IsHadSetKeepAliveAttribute()))
        {
            constexpr std::int32_t nodelay = 1;
            const runtime::socket::SocketView socket = pServerHttpHandler->getSocketView();

            if (-1 == runtime::socket::setSockOpt(socket, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof(nodelay)))
            {
                if (true)
                {
                    char strIpAddr[INET6_ADDRSTRLEN] = {};
                    std::uint16_t nPort = 0;

                    static_cast<void>(runtime::socket::getRemoteIpAddr(strIpAddr, nPort, socket));
                    RUNTIME_CORE_RUN_ERROR_LOG("Failed to set TCP_NODELAY option for keep-alive connection: ip:{} port:{} sessionId:{}",
                                     strIpAddr, nPort, pServerHttpHandler->GetSessionID());
                }

                return -1;
            }
            pServerHttpHandler->SetKeepAliveAttributeFlag();
        }
    }

    return 0;
}

std::forward_list<runtime::CServerUrlInfo>& runtime::CNestServerHttpService::GetUrlList() noexcept
{
    return m_lstUrl;
}

void runtime::CNestServerHttpService::AddUrlProc(const RuntimeString& rUrlInfo, IServerUrlProc* pUrlProc) noexcept
{
    const CServerUrlInfo serverUrlInfo(rUrlInfo, pUrlProc);

    m_lstUrl.push_front(serverUrlInfo);
}

std::uint16_t runtime::CNestServerHttpService::GetPortNo() const noexcept
{
    return m_nPortNo;
}

void runtime::CNestServerHttpService::SetPortNo(const std::uint16_t nPortNo) noexcept
{
    m_nPortNo = nPortNo;
}

void runtime::CNestServerHttpService::SetServerHttpDispatcher(CServerHttpDispatcher* pServerHttpDispatcher) noexcept
{
    m_pServerHttpDispatcher = pServerHttpDispatcher;
}

// ---------------------------------------------------------------------------
// SSE streaming wrappers
// ---------------------------------------------------------------------------

std::int32_t runtime::CNestServerHttpService::StartSseStream(const std::uint32_t nSessionID) noexcept
{
    CServerHttpHandler* pHandler = GetServerHttpHandler(nSessionID);
    if (!pHandler)
    {
        return -1;
    }

    m_bNotSendResponseDirect = false;
    pHandler->SetServiceProcessed();
    const auto result = pHandler->SendSseHeaders();
    if (result == CServerHttpHandler::SEND_MESSAGE_RESULT::SEND_MESSAGE_WAITING)
    {
        if (pHandler->RegisterHandler(*this, runtime::socket::kWriteMask))
        {
            OnHttpSendErrorMsg(pHandler);
            return -1;
        }
        this->CancelTimer(pHandler);
        this->setTimer(pHandler, GetTimeoutValue());
    }
    else if (result == CServerHttpHandler::SEND_MESSAGE_RESULT::SEND_MESSAGE_FAILED)
    {
        OnHttpSendErrorMsg(pHandler);
        return -1;
    }
    return 0;
}

std::int32_t runtime::CNestServerHttpService::PushSseEvent(
    const std::uint32_t nSessionID,
    const char* pData,
    const std::size_t nLen) noexcept
{
    CServerHttpHandler* pHandler = GetServerHttpHandler(nSessionID);
    if (!pHandler || !pHandler->IsSseActive())
    {
        return -1;
    }

    if (pHandler->HasPendingSseEvents() || pHandler->GetBufferLength() > 0)
    {
        static constexpr char kPfx[] = "data: ";
        static constexpr char kSfx[] = "\n\n";
        std::string evt;
        evt.reserve(sizeof(kPfx) - 1 + nLen + sizeof(kSfx) - 1);
        evt.append(kPfx, sizeof(kPfx) - 1);
        evt.append(pData, nLen);
        evt.append(kSfx, sizeof(kSfx) - 1);
        pHandler->QueueSseEvent(std::move(evt));
        return 0;
    }

    const auto result = pHandler->SendSseEvent(pData, nLen);
    if (result == CServerHttpHandler::SEND_MESSAGE_RESULT::SEND_MESSAGE_WAITING)
    {
        if (pHandler->RegisterHandler(*this, runtime::socket::kWriteMask))
        {
            OnHttpSendErrorMsg(pHandler);
            return -1;
        }
    }
    else if (result == CServerHttpHandler::SEND_MESSAGE_RESULT::SEND_MESSAGE_FAILED)
    {
        OnHttpSendErrorMsg(pHandler);
        return -1;
    }
    return 0;
}

std::int32_t runtime::CNestServerHttpService::EndSseStream(const std::uint32_t nSessionID) noexcept
{
    CServerHttpHandler* pHandler = GetServerHttpHandler(nSessionID);
    if (!pHandler)
    {
        return -1;
    }

    if (pHandler->HasPendingSseEvents() || pHandler->GetBufferLength() > 0)
    {
        pHandler->QueueSseEvent(std::string("data: [DONE]\n\n"));
        pHandler->SetSseActive(false);
        return 0;
    }

    const auto result = pHandler->FinishSseStream();
    if (result == CServerHttpHandler::SEND_MESSAGE_RESULT::SEND_MESSAGE_WAITING)
    {
        if (pHandler->RegisterHandler(*this, runtime::socket::kWriteMask))
        {
            OnHttpSendErrorMsg(pHandler);
            return -1;
        }
    }
    else if (result == CServerHttpHandler::SEND_MESSAGE_RESULT::SEND_MESSAGE_SUCCEED)
    {
        FinishSendProc(pHandler);
    }
    else
    {
        OnHttpSendErrorMsg(pHandler);
        return -1;
    }
    return 0;
}