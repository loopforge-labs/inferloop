// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/export.h"

#include "runtime_core/protocol/http/http_base.h"


namespace runtime
{
    class CEmptyHttpHead
    {
    public:
        CEmptyHttpHead() noexcept
            : m_nResultCode(200)
        {
        }

        void SetResultCode(const std::int32_t resultCode) noexcept
        {
            m_nResultCode = resultCode;
        }

        std::int32_t GetResultCode() const noexcept
        {
            return m_nResultCode;
        }

        static void HttpHeadBind() noexcept
        {
        }

        static void HttpHeadBind([[maybe_unused]] CHttpBase& head) noexcept
        {
        }

        static void HttpHeadBind([[maybe_unused]] HttpBuffer& key, [[maybe_unused]] HttpBuffer& value) noexcept
        {
        }

    private:
        std::int32_t m_nResultCode;
    };

    class RUNTIME_CORE_EXPORT IClientUrlProc
    {
    public:
        virtual ~IClientUrlProc() noexcept;

        virtual void OnInit() noexcept = 0;
        virtual void SetVersion(const char* pszVersion, std::size_t nVersionLen) noexcept = 0;

        virtual void SetResultCode(std::int32_t nResultCode) noexcept = 0;
        virtual std::int32_t GetResultCode() noexcept = 0;

        virtual void SetResultString(const char* pszResultString, std::size_t nResultStringLen) noexcept = 0;
        virtual std::int32_t OnParseHead(HttpBuffer& rKey, HttpBuffer& rValue) noexcept = 0;
        virtual std::int32_t OnServiceRsp(void* pParameter) noexcept = 0;
    };

    class CServerHttpHandler;

    class RUNTIME_CORE_EXPORT IServerUrlProc
    {
    public:
        virtual ~IServerUrlProc() noexcept;

        virtual void OnInit(const HttpBuffer& method, const HttpBuffer& uri, const HttpBuffer& version) noexcept = 0;
        virtual std::int32_t OnParseHead(HttpBuffer& rKey, HttpBuffer& rValue) noexcept = 0;
        virtual std::int32_t OnServiceReq(void* pParameter) noexcept = 0;

        virtual std::int32_t OnHttpRequest(CServerHttpHandler* pServerHttpHandler) noexcept = 0;
        virtual std::int32_t OnHttpRequestNoBody(CServerHttpHandler* pServerHttpHandler) noexcept = 0;
        virtual std::int32_t OnHttpRequestNotWholeBody(CServerHttpHandler* pServerHttpHandler) noexcept = 0;
        virtual std::int32_t OnContParseNotWholeBody(CServerHttpHandler* pServerHttpHandler) noexcept = 0;
        virtual std::int32_t OnContHttpRequestNotWholeBody(CServerHttpHandler* pServerHttpHandler) noexcept = 0;

        virtual void OnHttpReadErrorMsg(CServerHttpHandler* pServerHttpHandler) noexcept = 0;
        virtual void OnHttpSendErrorMsg(CServerHttpHandler* pServerHttpHandler) noexcept = 0;
        virtual void OnFinishSendMsg(CServerHttpHandler* pServerHttpHandler) noexcept = 0;
        virtual void OnTimerOutMsg(CServerHttpHandler* pServerHttpHandler) noexcept = 0;
        virtual void OnHttpProcErrorMsg(CServerHttpHandler* pServerHttpHandler) noexcept = 0;
    };

    template <typename HTTP_HEAD_TYPE, typename SERVICE_TYPE>
    class CClientUrlProc : public IClientUrlProc
    {
    public:
        explicit CClientUrlProc(SERVICE_TYPE& rService) noexcept
            : m_rService(rService)
        {
        }

        void OnInit() noexcept override
        {
            m_httpHead.HttpHeadBind();
        }

        void SetVersion(const char* pszVersion, const std::size_t nVersionLen) noexcept override
        {
            m_httpHead.SetVersion(pszVersion, nVersionLen);
        }

        void SetResultCode(const std::int32_t nResultCode) noexcept override
        {
            m_httpHead.SetOnlyResultCode(nResultCode);
        }

        std::int32_t GetResultCode() noexcept override
        {
            return m_httpHead.GetResultCode();
        }

        void SetResultString(const char* pszResultString, const std::size_t nResultStringLen) noexcept override
        {
            m_httpHead.SetResultString(pszResultString, nResultStringLen);
        }

        std::int32_t OnParseHead(HttpBuffer& rKey, HttpBuffer& rValue) noexcept override
        {
            m_httpHead.HttpHeadBind(rKey, rValue);

            return 0;
        }

        HTTP_HEAD_TYPE& GetHttpHead() noexcept
        {
            return m_httpHead;
        }

        SERVICE_TYPE& GetService() noexcept
        {
            return m_rService;
        }

    private:
        SERVICE_TYPE& m_rService;
        HTTP_HEAD_TYPE m_httpHead;
    };

    template <typename SERVICE_TYPE>
    class CClientUrlProc<CEmptyHttpHead, SERVICE_TYPE> : public IClientUrlProc
    {
    public:
        explicit CClientUrlProc(SERVICE_TYPE& rService) noexcept
            : m_rService(rService)
        {
        }

        void OnInit() noexcept override
        {
        }

        std::int32_t OnParseHead(HttpBuffer&, HttpBuffer&) noexcept override
        {
            return 0;
        }

        void SetVersion(const char*, const std::size_t) noexcept override
        {
        }

        void SetResultCode(const std::int32_t nResultCode) noexcept override
        {
            m_httpHead.SetResultCode(nResultCode);
        }

        std::int32_t GetResultCode() noexcept override
        {
            return m_httpHead.GetResultCode();
        }

        void SetResultString(const char*, const std::size_t) noexcept override
        {
        }

        CEmptyHttpHead& GetHttpHead() noexcept
        {
            return m_httpHead;
        }

        SERVICE_TYPE& GetService() noexcept
        {
            return m_rService;
        }

    private:
        SERVICE_TYPE& m_rService;
        CEmptyHttpHead m_httpHead;
    };

    template <typename HTTP_HEAD_TYPE, typename SERVICE_TYPE>
    class CServerUrlProc : public IServerUrlProc
    {
    public:
        explicit CServerUrlProc(SERVICE_TYPE& rService) noexcept
            : m_rService(rService)
        {
        }

        void OnInit(const HttpBuffer&, const HttpBuffer&, const HttpBuffer&) noexcept override
        {
            m_httpHead.HttpHeadBind();
        }

        std::int32_t OnParseHead(HttpBuffer& rKey, HttpBuffer& rValue) noexcept override
        {
            m_httpHead.HttpHeadBind(rKey, rValue);

            return 0;
        }

        HTTP_HEAD_TYPE& GetHttpHead() noexcept
        {
            return m_httpHead;
        }

        SERVICE_TYPE& GetService() noexcept
        {
            return m_rService;
        }

        std::int32_t OnHttpRequest(CServerHttpHandler* pServerHttpHandler) noexcept override
        {
            return GetService().OnHttpRequest(pServerHttpHandler);
        }

        std::int32_t OnHttpRequestNoBody(CServerHttpHandler* pServerHttpHandler) noexcept override
        {
            return GetService().OnHttpRequestNoBody(pServerHttpHandler);
        }

        std::int32_t OnHttpRequestNotWholeBody(CServerHttpHandler* pServerHttpHandler) noexcept override
        {
            return GetService().OnHttpRequestNotWholeBody(pServerHttpHandler);
        }

        std::int32_t OnContParseNotWholeBody(CServerHttpHandler* pServerHttpHandler) noexcept override
        {
            return GetService().OnContHttpRequestNotWholeBody(pServerHttpHandler);
        }

        std::int32_t OnContHttpRequestNotWholeBody(CServerHttpHandler* pServerHttpHandler) noexcept override
        {
            return GetService().OnContHttpRequestNotWholeBody(pServerHttpHandler);
        }

        void OnHttpSendErrorMsg(CServerHttpHandler* pServerHttpHandler) noexcept override
        {
            return GetService().OnHttpSendErrorMsg(pServerHttpHandler);
        }

        void OnTimerOutMsg(CServerHttpHandler* pServerHttpHandler) noexcept override
        {
            return GetService().OnTimerOutMsg(pServerHttpHandler);
        }

        void OnFinishSendMsg(CServerHttpHandler* pServerHttpHandler) noexcept override
        {
            return GetService().OnFinishSendMsg(pServerHttpHandler);
        }

        void OnHttpReadErrorMsg(CServerHttpHandler* pServerHttpHandler) noexcept override
        {
            return GetService().OnHttpReadErrorMsg(pServerHttpHandler);
        }

        void OnHttpProcErrorMsg(CServerHttpHandler* pServerHttpHandler) noexcept override
        {
            return GetService().OnHttpReadErrorMsg(pServerHttpHandler);
        }

    private:
        SERVICE_TYPE& m_rService;
        HTTP_HEAD_TYPE m_httpHead;
    };

    template <typename SERVICE_TYPE>
    class CServerUrlProc<CEmptyHttpHead, SERVICE_TYPE> : public IServerUrlProc
    {
    public:
        explicit CServerUrlProc(SERVICE_TYPE& rService) noexcept
            : m_rService(rService)
        {
        }

        void OnInit(const HttpBuffer&, const HttpBuffer&, const HttpBuffer&) noexcept override
        {
        }

        std::int32_t OnParseHead(HttpBuffer&, HttpBuffer&) noexcept override
        {
            return 0;
        }

        CEmptyHttpHead& GetHttpHead() noexcept
        {
            return m_httpHead;
        }

        SERVICE_TYPE& GetService() noexcept
        {
            return m_rService;
        }

        std::int32_t OnHttpRequest(CServerHttpHandler* pServerHttpHandler) noexcept override
        {
            return GetService().OnHttpRequest(pServerHttpHandler);
        }

        std::int32_t OnHttpRequestNoBody(CServerHttpHandler* pServerHttpHandler) noexcept override
        {
            return GetService().OnHttpRequestNoBody(pServerHttpHandler);
        }

        std::int32_t OnHttpRequestNotWholeBody(CServerHttpHandler* pServerHttpHandler) noexcept override
        {
            return GetService().OnHttpRequestNotWholeBody(pServerHttpHandler);
        }

        std::int32_t OnContParseNotWholeBody(CServerHttpHandler* pServerHttpHandler) noexcept override
        {
            return GetService().OnContHttpRequestNotWholeBody(pServerHttpHandler);
        }

        std::int32_t OnContHttpRequestNotWholeBody(CServerHttpHandler* pServerHttpHandler) noexcept override
        {
            return GetService().OnContHttpRequestNotWholeBody(pServerHttpHandler);
        }

        void OnHttpSendErrorMsg(CServerHttpHandler* pServerHttpHandler) noexcept override
        {
            return GetService().OnHttpSendErrorMsg(pServerHttpHandler);
        }

        void OnTimerOutMsg(CServerHttpHandler* pServerHttpHandler) noexcept override
        {
            return GetService().OnTimerOutMsg(pServerHttpHandler);
        }

        void OnFinishSendMsg(CServerHttpHandler* pServerHttpHandler) noexcept override
        {
            return GetService().OnFinishSendMsg(pServerHttpHandler);
        }

        void OnHttpReadErrorMsg(CServerHttpHandler* pServerHttpHandler) noexcept override
        {
            return GetService().OnHttpReadErrorMsg(pServerHttpHandler);
        }

        void OnHttpProcErrorMsg(CServerHttpHandler* pServerHttpHandler) noexcept override
        {
            return GetService().OnHttpReadErrorMsg(pServerHttpHandler);
        }

    private:
        SERVICE_TYPE& m_rService;
        CEmptyHttpHead m_httpHead;
    };
} // namespace runtime