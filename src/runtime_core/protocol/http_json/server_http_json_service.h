// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/export.h"

#include "runtime_core/protocol/http/nest_server_http_service.h"
#include "runtime_core/protocol/http/server_http_handler.h"

#include "runtime_core/codec/json_codec/json_codec.h"

namespace runtime
{
    class CServerJsonRequestParam
    {
    public:
        CServerJsonRequestParam(SJsonReader* reader, CServerHttpHandler* pServerHttpHandler, RuntimeString& rErrorInfo) noexcept;

        SJsonReader* m_reader;
        CServerHttpHandler* m_pServerHttpHandler;
        RuntimeString& m_rErrorInfo;
    };

    template <typename HTTP_HEAD_TYPE, typename HTTP_BODY_TYPE, typename SERVICE_TYPE>
    class CServerJsonUrlProc final : public CServerUrlProc<HTTP_HEAD_TYPE, SERVICE_TYPE>
    {
        using father_type = CServerUrlProc<HTTP_HEAD_TYPE, SERVICE_TYPE>;

    public:
        explicit CServerJsonUrlProc(SERVICE_TYPE& rService) noexcept;

        inline std::int32_t OnServiceReq(void* pParameter) noexcept override;
        inline HTTP_BODY_TYPE& GetBodyType() noexcept;

    private:
        HTTP_BODY_TYPE m_body;
    };

    class RUNTIME_CORE_EXPORT CServerHttpJsonService : public CNestServerHttpService
    {
    public:
        ~CServerHttpJsonService() noexcept override;

        std::int32_t OnInit() noexcept override;

        std::int32_t OnHttpRequestImpl(CServerHttpHandler* pServerHttpHandler) noexcept override;
        std::int32_t OnHttpRequestNotWholeBodyImpl(CServerHttpHandler* pServerHttpHandler) noexcept override;
        std::int32_t OnContHttpRequestNotWholeBodyImpl(CServerHttpHandler* pServerHttpHandler) noexcept override;
        std::int32_t OnHttpRequestNoBodyImpl(CServerHttpHandler* pServerHttpHandler) noexcept override;

        template <typename HTTP_HEAD_TYPE, typename HTTP_BODY_TYPE, typename SERVICE_TYPE>
        std::int32_t OnJsonRequest(CServerJsonUrlProc<HTTP_HEAD_TYPE, HTTP_BODY_TYPE, SERVICE_TYPE>& rJsonUrlProc, CServerJsonRequestParam* pJsonRequestParam) noexcept;

    protected:
        template <typename JSON_BODY_TYPE>
        inline std::int32_t SendHttpJsonResponse(JSON_BODY_TYPE& rJsonBodyType, std::uint32_t nSessionID, std::uint32_t nStatusCode = 200) noexcept;

        template <typename JSON_BODY_TYPE>
        std::int32_t SendHttpJsonResponse(JSON_BODY_TYPE& rJsonBodyType, CHttpRsp& rHttpRsp, std::uint32_t nSessionID, std::uint32_t nStatusCode = 200) noexcept;

        virtual std::int32_t OnBindJsonProc(bool bOnInit) noexcept;

    private:
        static std::int32_t OnHttpJsonRequest(SJsonReader* reader, CServerHttpHandler* pServerHttpHandler, RuntimeString& rErrorInfo) noexcept;
        void SendErrorResponse(CServerHttpHandler* pServerHttpHandler, const RuntimeString& rErrorInfo) noexcept;
    };

    template <typename HTTP_HEAD_TYPE, typename JSON_TYPE, typename SERVICE_TYPE>
    IServerUrlProc* GetJsonServerUrlProc(HTTP_HEAD_TYPE&, JSON_TYPE&, SERVICE_TYPE& rService)
    {
        using SERVER_JSON_URL_PROC = CServerJsonUrlProc<HTTP_HEAD_TYPE, JSON_TYPE, SERVICE_TYPE>;

        return new (std::nothrow) SERVER_JSON_URL_PROC(rService);
    }
} // namespace runtime
#define BEGIN_BIND_SERVER_JSON_MESSAGE                                \
    std::int32_t OnBindJsonProc(const bool bOnInit) noexcept override \
    {
#define BIND_SERVER_JSON_MESSAGEIMPL(URL_STRING, HTTP_HEAD_TYPE, JSON_TYPE)               \
    if (bOnInit)                                                                          \
    {                                                                                     \
        HTTP_HEAD_TYPE HttpHead;                                                          \
        JSON_TYPE json;                                                                   \
        runtime::IServerUrlProc* pUrlProc = runtime::GetJsonServerUrlProc(HttpHead, json, *this); \
        runtime::RuntimeString sUrlInfo(RUNTIME_CORE_STR_PARAM(URL_STRING));                              \
        AddUrlProc(sUrlInfo, pUrlProc);                                                   \
    }                                                                                     \
    else                                                                                  \
    {                                                                                     \
    }

#define END_BIND_SERVER_JSON_MESSAGE \
    return 0;                        \
    }

#define BIND_SERVER_JSON_MESSAGE_WITH_HTTP_HEAD(URL_STRING, HTTP_HEAD_TYPE, JSON_TYPE) BIND_SERVER_JSON_MESSAGEIMPL(URL_STRING, HTTP_HEAD_TYPE, JSON_TYPE)
#define BIND_SERVER_JSON_MESSAGE(URL_STRING, JSON_TYPE) BIND_SERVER_JSON_MESSAGEIMPL(URL_STRING, runtime::CEmptyHttpHead, JSON_TYPE)

#include "runtime_core/protocol/http_json/server_http_json_service.inl"