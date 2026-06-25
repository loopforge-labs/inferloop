// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/log.h"
#include "runtime_core/protocol/http_json/server_http_json_service.h"

runtime::CServerJsonRequestParam::CServerJsonRequestParam(SJsonReader* reader, CServerHttpHandler* pServerHttpHandler, RuntimeString& rErrorInfo) noexcept
    : m_reader(reader)
    , m_pServerHttpHandler(pServerHttpHandler)
    , m_rErrorInfo(rErrorInfo)
{
}

runtime::CServerHttpJsonService::~CServerHttpJsonService() noexcept = default;

std::int32_t runtime::CServerHttpJsonService::OnInit() noexcept
{
    RUNTIME_CORE_FWD_CALL(CNestServerHttpService::OnInit());

    OnBindJsonProc(true);

    return 0;
}

std::int32_t runtime::CServerHttpJsonService::OnHttpRequestImpl(CServerHttpHandler* pServerHttpHandler) noexcept
{
    if (!pServerHttpHandler)
    {
        return -1;
    }
    if (SJsonReader* reader = CreateJsonReader(pServerHttpHandler->GetServerHttpReqRef().GetBodyRef().GetBuffer(), pServerHttpHandler->GetServerHttpReqRef().GetBodyRef().GetSize()))
    {
        if (RuntimeString sErrorInfo; -1 == OnHttpJsonRequest(reader, pServerHttpHandler, sErrorInfo))
        {
            SendErrorResponse(pServerHttpHandler, sErrorInfo);
        }
        JsonReaderFree(reader);
    }
    else
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Can't create rest reader.");

        return -1;
    }

    return 0;
}

std::int32_t runtime::CServerHttpJsonService::OnHttpRequestNotWholeBodyImpl(CServerHttpHandler* pServerHttpHandler) noexcept
{
    if (!pServerHttpHandler)
    {
        return -1;
    }
    std::int32_t nRes = 0;

    if (SJsonReader* reader = CreateJsonReader(pServerHttpHandler->GetServerHttpReqRef().GetBodyRef().GetBuffer(), pServerHttpHandler->GetServerHttpReqRef().GetBodyRef().GetSize()))
    {
        RuntimeString sErrorInfo;
        nRes = OnHttpJsonRequest(reader, pServerHttpHandler, sErrorInfo);

        JsonReaderFree(reader);

        if (-1 == nRes)
        {
            SendErrorResponse(pServerHttpHandler, sErrorInfo);
            nRes = 0;
        }
    }
    else
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Can't create rest reader.");

        return -1;
    }

    return nRes;
}

std::int32_t runtime::CServerHttpJsonService::OnHttpRequestNoBodyImpl(CServerHttpHandler*) noexcept
{
    return -1;
}

std::int32_t runtime::CServerHttpJsonService::OnContHttpRequestNotWholeBodyImpl(CServerHttpHandler* pServerHttpHandler) noexcept
{
    return OnHttpRequestNotWholeBodyImpl(pServerHttpHandler);
}

/**
 * Send error response to client with JSON-formatted error details
 *
 * This function creates an HTTP response with JSON error information
 * and sends it to the client when JSON request processing fails.
 *
 * @param pServerHttpHandler Handler for the HTTP connection
 * @param rErrorInfo Error description to include in response
 */
void runtime::CServerHttpJsonService::SendErrorResponse(CServerHttpHandler* pServerHttpHandler, const RuntimeString& rErrorInfo) noexcept
{
    RUNTIME_CORE_RUN_ERROR_LOG("Sending error response to client [Session {}]: {}",
                      pServerHttpHandler->GetSessionID(),
                      rErrorInfo.c_str());

    CHttpRsp httpRsp;

    httpRsp.GetHttpRspMethodRef().SetVersion(RUNTIME_CORE_STR_PARAM("HTTP/1.1"));
    httpRsp.GetHttpRspMethodRef().SetResultCode(400);

    if (!rErrorInfo.isEmpty())
    {
        HttpBlob& rBody = httpRsp.GetBodyRef();

        RuntimeString strErrorInfo(RUNTIME_CORE_STR_PARAM("{\"error\":{\"code\":\"10001\",\"message\":\""));
        strErrorInfo += rErrorInfo;
        strErrorInfo.Append(RUNTIME_CORE_STR_PARAM("\",\"details\":[]}}"));

        // SendHttpNestResponse copies the buffer via SendSdpHttpHandlerMessage,
        // so it's safe to use stack-allocated strErrorInfo's Data() pointer temporarily
        rBody.SetBuffer(strErrorInfo.Data());
        rBody.SetSize(strErrorInfo.Size());
    }

    RuntimeString contentType(RUNTIME_CORE_STR_PARAM("application/json; charset=utf-8"));
    httpRsp.PushKeyValue(RUNTIME_CORE_STR_PARAM("Content-Type"), contentType);

    /**
     * Send response and cleanup
     *
     * SendHttpNestResponse -> SendHttpResponse -> SendSdpHttpHandlerMessage* will copy the body buffer if needed, so the stack strErrorInfo is safe.
     * We clear the body buffer pointer afterward for defensive programming.
     */
    SendHttpNestResponse(httpRsp, pServerHttpHandler);
    httpRsp.GetBodyRef().SetBuffer(nullptr);
    httpRsp.GetBodyRef().SetSize(0);
}

std::int32_t runtime::CServerHttpJsonService::OnHttpJsonRequest(SJsonReader* reader, CServerHttpHandler* pServerHttpHandler, RuntimeString& rErrorInfo) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(!pServerHttpHandler))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Server HTTP handler is null");
        return -1;
    }

    IServerUrlProc* pUrlProc = pServerHttpHandler->GetUrlProc();
    if (RUNTIME_CORE_UNLIKELY(!pUrlProc))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("URL processor is null");
        return -1;
    }

    CServerJsonRequestParam jsonRequestParam(reader, pServerHttpHandler, rErrorInfo);
    return pUrlProc->OnServiceReq(&jsonRequestParam);
}

std::int32_t runtime::CServerHttpJsonService::OnBindJsonProc(const bool) noexcept
{
    return 0;
}