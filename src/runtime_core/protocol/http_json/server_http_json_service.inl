// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

template <typename HTTP_HEAD_TYPE, typename HTTP_BODY_TYPE, typename SERVICE_TYPE>
inline runtime::CServerJsonUrlProc<HTTP_HEAD_TYPE, HTTP_BODY_TYPE, SERVICE_TYPE>::CServerJsonUrlProc(SERVICE_TYPE& rService) noexcept
    : CServerUrlProc<HTTP_HEAD_TYPE, SERVICE_TYPE>::CServerUrlProc(rService)
{
}

/**
 * Send HTTP response with JSON payload
 *
 * This template function serializes an object to JSON and sends it as an HTTP response.
 * It handles:
 * - Object serialization using JsonEncode
 * - HTTP headers setup including content type
 * - CORS headers configuration
 * - Response transmission and resource cleanup
 *
 * @param rJsonBodyType Object to serialize as JSON response body
 * @param rHttpRsp HTTP response object to populate
 * @param nSessionID Client session identifier
 * @param nStatusCode HTTP status code (defaults to 200)
 * @return 0 on success, -1 on failure
 */
template <typename JSON_BODY_TYPE>
std::int32_t runtime::CServerHttpJsonService::SendHttpJsonResponse(
    JSON_BODY_TYPE& rJsonBodyType,
    CHttpRsp& rHttpRsp,
    const std::uint32_t nSessionID,
    const std::uint32_t nStatusCode) noexcept
{
    if (CServerHttpHandler* pServerHttpHandler = GetServerHttpHandler(nSessionID))
    {
        auto jsonWriterDeleter = [](SJsonWriter* w)
        { if(w) JsonWriterFree(w); };
        std::unique_ptr<SJsonWriter, decltype(jsonWriterDeleter)> writer(runtime::JsonEncode(rJsonBodyType), jsonWriterDeleter);

        if (!writer)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("JSON encoding failed for session {}", nSessionID);
            OnHttpSendErrorMsg(pServerHttpHandler);
            return -1;
        }

        rHttpRsp.GetHttpRspMethodRef().SetVersion(RUNTIME_CORE_STR_PARAM("HTTP/1.1"));
        rHttpRsp.GetHttpRspMethodRef().SetResultCode(nStatusCode);

        RuntimeString str(RUNTIME_CORE_STR_PARAM("application/json; charset="));
        str.Append(RUNTIME_CORE_STR_PARAM(DEF_UTF8_CHARSET));
        rHttpRsp.PushKeyValue(RUNTIME_CORE_STR_PARAM(DEF_CONTENT_TYPE_STRING), str);

        str = '*';
        rHttpRsp.PushKeyValue(RUNTIME_CORE_STR_PARAM("Access-Control-Allow-Origin"), str);

        str.Assign(RUNTIME_CORE_STR_PARAM("GET, POST, PUT, DELETE, OPTIONS"));
        rHttpRsp.PushKeyValue(RUNTIME_CORE_STR_PARAM("Access-Control-Allow-Methods"), str);
        rHttpRsp.PushKeyValue(RUNTIME_CORE_STR_PARAM("Access-Control-Request-Methods"), str);

        str.Assign(RUNTIME_CORE_STR_PARAM("Content-Type,X-Requested-With,token"));
        rHttpRsp.PushKeyValue(RUNTIME_CORE_STR_PARAM("Access-Control-Allow-Headers"), str);

        rHttpRsp.GetBodyRef().SetBuffer(writer->m_pBuffer);
        rHttpRsp.GetBodyRef().SetSize(writer->m_nCurrentPos);

        auto nRes = SendHttpNestResponse(rHttpRsp, pServerHttpHandler);

        rHttpRsp.GetBodyRef().SetBuffer(nullptr);
        rHttpRsp.GetBodyRef().SetSize(0);

        return nRes;
    }

    RUNTIME_CORE_RUN_ERROR_LOG("pServerHttpHandler is null.");

    return -1;
}

template <typename JSON_BODY_TYPE>
inline std::int32_t runtime::CServerHttpJsonService::SendHttpJsonResponse(JSON_BODY_TYPE& rJsonBodyType, const std::uint32_t nSessionID, const std::uint32_t nStatusCode) noexcept
{
    CHttpRsp rHttpRsp;

    return SendHttpJsonResponse(rJsonBodyType, rHttpRsp, nSessionID, nStatusCode);
}

template <typename SERVICE_TYPE, typename HTTP_BODY_TYPE, typename HTTP_HEAD_TYPE>
class CServerJsonForwarCaller
{
public:
    static std::int32_t ForwarCallJsonRequest(SERVICE_TYPE& rService, HTTP_HEAD_TYPE& rHttpHead, HTTP_BODY_TYPE& rHttpBody, const std::uint32_t nSessionID) noexcept
    {
        return rService.JsonServiceMessage(rHttpHead, rHttpBody, nSessionID);
    }
};

template <typename SERVICE_TYPE, typename HTTP_BODY_TYPE>
class CServerJsonForwarCaller<SERVICE_TYPE, HTTP_BODY_TYPE, runtime::CEmptyHttpHead>
{
public:
    static std::int32_t ForwarCallJsonRequest(SERVICE_TYPE& rService, runtime::CEmptyHttpHead&, HTTP_BODY_TYPE& rHttpBody, const std::uint32_t nSessionID) noexcept
    {
        return rService.JsonServiceMessage(rHttpBody, nSessionID);
    }
};

template <typename HTTP_HEAD_TYPE, typename HTTP_BODY_TYPE, typename SERVICE_TYPE>
std::int32_t runtime::CServerHttpJsonService::OnJsonRequest(CServerJsonUrlProc<HTTP_HEAD_TYPE, HTTP_BODY_TYPE, SERVICE_TYPE>& rJsonUrlProc, CServerJsonRequestParam* pJsonRequestParam) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(!pJsonRequestParam))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("JSON request parameter is null");
        return -1;
    }

    if (RUNTIME_CORE_UNLIKELY(!pJsonRequestParam->m_reader))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("JSON reader is null");
        return -1;
    }

    if (RUNTIME_CORE_UNLIKELY(!pJsonRequestParam->m_pServerHttpHandler))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Server HTTP handler is null");
        return -1;
    }

    if (runtime::JsonDecode(rJsonUrlProc.GetBodyType(), pJsonRequestParam->m_reader))
    {
        const std::int32_t nRes = pJsonRequestParam->m_reader->m_bHalfPackage ? 1 : -1;
        if (-1 == nRes)
        {
            RUNTIME_CORE_RUN_WARNING_LOG("Failed to decode rest server message, error info:{}.", pJsonRequestParam->m_rErrorInfo.c_str());
        }
        else
        {
            RUNTIME_CORE_RUN_INFO_LOG("Half package at rest server.");
        }
        return nRes;
    }

    pJsonRequestParam->m_pServerHttpHandler->SetServiceProcessed();

    return CServerJsonForwarCaller<SERVICE_TYPE, HTTP_BODY_TYPE, HTTP_HEAD_TYPE>::ForwarCallJsonRequest(rJsonUrlProc.GetService(), rJsonUrlProc.GetHttpHead(), rJsonUrlProc.GetBodyType(), pJsonRequestParam->m_pServerHttpHandler->GetSessionID());
}

template <typename HTTP_HEAD_TYPE, typename HTTP_BODY_TYPE, typename SERVICE_TYPE>
inline std::int32_t runtime::CServerJsonUrlProc<HTTP_HEAD_TYPE, HTTP_BODY_TYPE, SERVICE_TYPE>::OnServiceReq(void* pParameter) noexcept
{
    m_body.JsonBind();
    auto pJsonRequestParam = static_cast<CServerJsonRequestParam*>(pParameter);

    return father_type::GetService().OnJsonRequest(*this, pJsonRequestParam);
}

template <typename HTTP_HEAD_TYPE, typename HTTP_BODY_TYPE, typename SERVICE_TYPE>
inline HTTP_BODY_TYPE& runtime::CServerJsonUrlProc<HTTP_HEAD_TYPE, HTTP_BODY_TYPE, SERVICE_TYPE>::GetBodyType() noexcept
{
    return m_body;
}