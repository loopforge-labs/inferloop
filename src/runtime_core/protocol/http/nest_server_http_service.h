// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once
#include <forward_list>
#include <map>
#include <deque>

#include "runtime_core/export.h"



#include "runtime_core/protocol/http/http_common.h"
#include "runtime_core/protocol/http/i_url_proc.h"
#include "runtime_core/reactor/service_reactor.h"
#include "runtime_core/reactor/reactor_handler.h"

namespace runtime
{
    class CServerUrlInfo
    {
    public:
        CServerUrlInfo() noexcept
            : m_pUrlProc(nullptr)
        {
        }

        CServerUrlInfo(const RuntimeString& sUrl, IServerUrlProc* pUrlProc) noexcept
            : m_sUrl(sUrl)
            , m_pUrlProc(pUrlProc)
        {
        }

        CServerUrlInfo(const CServerUrlInfo& rServerUrlInfo) noexcept
            : m_sUrl(rServerUrlInfo.m_sUrl)
            , m_pUrlProc(rServerUrlInfo.m_pUrlProc)
        {
        }

        CServerUrlInfo& operator=(const CServerUrlInfo& rServerUrlInfo) noexcept;
        RuntimeString m_sUrl;
        IServerUrlProc* m_pUrlProc;
    };

    class CServerHttpHandler;
    class CServerHttpDispatcher;

    class RUNTIME_CORE_EXPORT CNestServerHttpService : public runtime::ServiceReactor
    {
    protected:
        static constexpr std::uint32_t EN_TIME_OUT_VALUE = 30;

    public:
        CNestServerHttpService() noexcept;

        std::int32_t OnExit() noexcept override;
        runtime::ServiceReactor::ChannelHandler* AllocateChannelServiceHandler() noexcept override;

        virtual std::int32_t OnHttpRequest(CServerHttpHandler* pServerHttpHandler) noexcept;
        virtual std::int32_t OnHttpRequestNotWholeBody(CServerHttpHandler* pServerHttpHandler) noexcept;
        virtual std::int32_t OnContHttpRequestNotWholeBody(CServerHttpHandler* pServerHttpHandler) noexcept;
        virtual std::int32_t OnHttpRequestNoBody(CServerHttpHandler* pServerHttpHandler) noexcept;

        virtual void OnHttpProcErrorMsg(CServerHttpHandler* pServerHttpHandler) noexcept;
        virtual void OnHttpReadErrorMsg(CServerHttpHandler* pServerHttpHandler) noexcept;
        virtual void OnFinishSendMsg(CServerHttpHandler* pServerHttpHandler) noexcept;
        virtual void OnHttpSendErrorMsg(CServerHttpHandler* pServerHttpHandler) noexcept;
        virtual void OnTimerOutMsg(CServerHttpHandler* pServerHttpHandler) noexcept;

        virtual void OnHttpReadError(CServerHttpHandler* pServerHttpHandler) noexcept;
        virtual void OnHttpSendError(CServerHttpHandler* pServerHttpHandler) noexcept;
        virtual void OnFinishSend(CServerHttpHandler* pServerHttpHandler) noexcept;

        std::forward_list<CServerUrlInfo>& GetUrlList() noexcept;

        void AddUrlProc(const RuntimeString& rUrlInfo, IServerUrlProc* pUrlProc) noexcept;

        std::uint16_t GetPortNo() const noexcept;
        void SetPortNo(std::uint16_t nPortNo) noexcept;
        void SetServerHttpDispatcher(CServerHttpDispatcher* pServerHttpDispatcher) noexcept;

    protected:
        enum
        {
            HTTP_REQUEST_PROC_SUCCEED = 0,
            HTTP_REQUEST_PROC_FAILED = -1,
            HTTP_REQUEST_PROC_NOT_FINISH = 1
        };

        virtual std::int32_t OnHttpRequestImpl(CServerHttpHandler* pServerHttpHandler) noexcept = 0;
        virtual std::int32_t OnHttpRequestNotWholeBodyImpl(CServerHttpHandler* pServerHttpHandler) noexcept = 0;
        virtual std::int32_t OnContHttpRequestNotWholeBodyImpl(CServerHttpHandler* pServerHttpHandler) noexcept = 0;
        virtual std::int32_t OnHttpRequestNoBodyImpl(CServerHttpHandler* pServerHttpHandler) noexcept = 0;

        void SendDummyHttpResponse(std::uint32_t nSessionID) noexcept;
        std::int32_t SendHttpNestResponse(CHttpRsp& rHttpRsp, CServerHttpHandler* pServerHttpHandler) noexcept;
        CServerHttpHandler* GetServerHttpHandler(std::uint32_t nSessionID) noexcept;

        std::uint32_t GetTimeoutValue() const noexcept;
        void SetTimeoutValue(std::uint32_t nTimeoutValue) noexcept;

        void Disconnect(std::uint32_t nSessionID) noexcept;
        void SendHttpException(std::uint32_t nSessionID, const std::uint32_t nResultCode) noexcept;

        // --- SSE streaming wrappers (session-ID based) ---
        std::int32_t StartSseStream(std::uint32_t nSessionID) noexcept;
        std::int32_t PushSseEvent(std::uint32_t nSessionID, const char* pData, std::size_t nLen) noexcept;
        std::int32_t EndSseStream(std::uint32_t nSessionID) noexcept;
        virtual void ReleaseHandler(CServerHttpHandler* pServerHttpHandler, runtime::socket::CloseMode mode = runtime::socket::CloseMode::Immediate) noexcept;

    private:
        enum EN_HTTP_REQUEST_PROC_ARGU
        {
            HAVE_WHOLE_BODY,
            HAVE_NOT_WHOLE_BODY,
            HAVE_NO_BODY
        };

        std::int32_t DoHttpRequestProc(CServerHttpHandler* pServerHttpHandler, EN_HTTP_REQUEST_PROC_ARGU argu) noexcept;
        static std::int32_t SetKeepAliveAttribute(CServerHttpHandler* pServerHttpHandler) noexcept;
        void OnHttpErrorImpl(CServerHttpHandler* pServerHttpHandler) noexcept;
        void FinishSendProc(CServerHttpHandler* pServerHttpHandler) noexcept;

        std::uint32_t AllocSessionID() noexcept
        {
            return ++m_nSessionID ? m_nSessionID : ++m_nSessionID;
        }

        using receiver_map_type = std::map<std::uint32_t, CServerHttpHandler*>;

        receiver_map_type m_mapReceiverHandler;
        CServerHttpHandler* m_pServerHttpHandler;
        CServerHttpDispatcher* m_pServerHttpDispatcher;

        std::forward_list<CServerUrlInfo> m_lstUrl;
        std::uint32_t m_nSessionID;
        std::uint32_t m_nTimeoutValue;
        std::uint16_t m_nPortNo;
        bool m_bNotSendResponseDirect;
    };
} // namespace runtime
#include "runtime_core/protocol/http/nest_server_http_service.inl"