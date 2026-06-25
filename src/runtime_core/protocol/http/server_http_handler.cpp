// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/utils/string_utils.h"
#include "runtime_core/log.h"
#include <cstring>
#include "runtime_core/protocol/http/server_http_handler.h"

runtime::CServerHttpHandler::CServerHttpHandler(CServerHttpDispatcher& rServerHttpDispatcher, IHandleStream* pHandleStream, const std::uint16_t nPortNo) noexcept
    : CHttpHandler(pHandleStream)
    , m_rServerHttpDispatcher(rServerHttpDispatcher)
    , m_pUrlProc(nullptr)
    , m_nSessionID(0)
    , m_nPortNo(nPortNo)
    , m_bServiceprocessed(false)
    , m_bHadSetKeepAliveAttribute(false)
    , m_bKeepAliveIdle(true)
{
}

runtime::CServerHttpHandler::~CServerHttpHandler() noexcept
{
    m_ServerHttpReq.Clear();
}

std::int32_t runtime::CServerHttpHandler::OnParseMethod(HttpBuffer& method, HttpBuffer& uri, HttpBuffer& version) noexcept
{
    m_pUrlProc = m_rServerHttpDispatcher.GetUrlProc(uri, GetPortNo());
    if (m_pUrlProc)
    {
        m_pUrlProc->OnInit(method, uri, version);
        m_ServerHttpReq.GetHttpReqMethodRef().SetMethodName(method);
        m_ServerHttpReq.GetHttpReqMethodRef().SetURL(uri);

        if (version.m_pBuffer)
        {
            m_ServerHttpReq.GetHttpReqMethodRef().SetVersion(version);
        }
        else
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Http version field is not found.");

            return -1;
        }

        return 0;
    }

    if (true && uri.m_pBuffer && uri.m_nBufferLen > 0)
    {
        RUNTIME_CORE_RUN_INFO_LOG("URL handler not found: {}", std::string_view(uri.m_pBuffer, uri.m_nBufferLen));
    }

    return -1;
}

void runtime::CServerHttpHandler::OnTimer() noexcept
{
    if (m_pUrlProc)
    {
        m_pUrlProc->OnTimerOutMsg(this);
    }
    else
    {
        m_rServerHttpDispatcher.OnTimerOutMsg(this);
    }
}

std::int32_t runtime::CServerHttpHandler::OnParseHead(HttpBuffer& rKey, HttpBuffer& rValue) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(!m_pUrlProc))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("URL processor is null in OnParseHead");
        return -1;
    }

    m_pUrlProc->OnParseHead(rKey, rValue);

    if (!strncasecmp(rKey.m_pBuffer, DEF_CONTENT_TYPE_STRING, RUNTIME_CORE_STR_LEN(DEF_CONTENT_TYPE_STRING)))
    {
        ParseContentType(rValue.m_pBuffer, rValue.m_nBufferLen);
    }
    else
    {
        RUNTIME_CORE_FWD_CALL(CHttpHandler::OnParseHead(rKey, rValue));
    }

    return 0;
}

void runtime::CServerHttpHandler::OnProcError() noexcept
{
    if (m_pUrlProc)
    {
        m_pUrlProc->OnHttpProcErrorMsg(this);
    }
    else
    {
        m_rServerHttpDispatcher.OnHttpProcErrorMsg(this);
    }
}

void runtime::CServerHttpHandler::OnReadError() noexcept
{
    if (m_pUrlProc)
    {
        m_pUrlProc->OnHttpReadErrorMsg(this);
    }
    else
    {
        m_rServerHttpDispatcher.OnHttpReadErrorMsg(this);
    }
}

void runtime::CServerHttpHandler::OnSendError() noexcept
{
    if (RUNTIME_CORE_UNLIKELY(!m_pUrlProc))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("URL processor is null in OnSendError");
        return;
    }

    m_pUrlProc->OnHttpSendErrorMsg(this);
}

std::int32_t runtime::CServerHttpHandler::OnParseBody(char* pBuffer, const std::size_t BufferLen) noexcept
{
    m_ServerHttpReq.GetBodyRef().SetBuffer(pBuffer);
    m_ServerHttpReq.GetBodyRef().SetSize(BufferLen);
    m_bKeepAliveIdle = false;

    if (RUNTIME_CORE_UNLIKELY(!m_pUrlProc))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("URL processor is null in OnParseBody");
        return -1;
    }

    return m_pUrlProc->OnHttpRequest(this);
}

std::int32_t runtime::CServerHttpHandler::OnParseNotWholeBody(char* pBuffer, const std::size_t BufferLen) noexcept
{
    m_ServerHttpReq.GetBodyRef().SetBuffer(pBuffer);
    m_ServerHttpReq.GetBodyRef().SetSize(BufferLen);
    m_bKeepAliveIdle = false;

    if (RUNTIME_CORE_UNLIKELY(!m_pUrlProc))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("URL processor is null in OnParseNotWholeBody");
        return -1;
    }

    return m_pUrlProc->OnHttpRequestNotWholeBody(this);
}

std::int32_t runtime::CServerHttpHandler::OnContParseNotWholeBody(char* pBuffer, const std::size_t nBufferLen) noexcept
{
    m_ServerHttpReq.GetBodyRef().SetBuffer(pBuffer);
    m_ServerHttpReq.GetBodyRef().SetSize(nBufferLen);
    m_bKeepAliveIdle = false;

    if (RUNTIME_CORE_UNLIKELY(!m_pUrlProc))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("URL processor is null in OnContParseNotWholeBody");
        return -1;
    }

    return m_pUrlProc->OnContHttpRequestNotWholeBody(this);
}

std::int32_t runtime::CServerHttpHandler::OnNoBodyProc() noexcept
{
    m_ServerHttpReq.GetBodyRef().SetBuffer(nullptr);
    m_ServerHttpReq.GetBodyRef().SetSize(0);

    if (RUNTIME_CORE_UNLIKELY(!m_pUrlProc))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("URL processor is null in OnNoBodyProc");
        return -1;
    }

    return m_pUrlProc->OnHttpRequestNoBody(this);
}

void runtime::CServerHttpHandler::OnFinishSend() noexcept
{
    if (RUNTIME_CORE_UNLIKELY(!m_pUrlProc))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("URL processor is null in OnFinishSend");
        return;
    }

    m_pUrlProc->OnFinishSendMsg(this);
}

void runtime::CServerHttpHandler::HandleException() noexcept
{
    if (m_pUrlProc)
    {
        m_pUrlProc->OnHttpReadErrorMsg(this);
    }
    else
    {
        m_rServerHttpDispatcher.OnHttpReadErrorMsg(this);
    }
}

runtime::CServerHttpReq& runtime::CServerHttpHandler::GetServerHttpReqRef() noexcept
{
    return m_ServerHttpReq;
}

runtime::CServerHttpHandler::SEND_MESSAGE_RESULT runtime::CServerHttpHandler::SendHttpResponse(CHttpRsp& rHttpRsp) noexcept
{
    const bool bChunked = IsChunkedModule();
    const bool bKeepAlive = IsKeepAlive();

    if (RUNTIME_CORE_UNLIKELY(bChunked))
    {
        rHttpRsp.SetChunked(true);
    }

    if (bKeepAlive)
    {
        rHttpRsp.PushKeyValue(RUNTIME_CORE_STR_PARAM(DEF_CONNECTION_STRING), RUNTIME_CORE_STR_PARAM(DEF_KEEP_ALIVE_STRING));
    }
    else
    {
        rHttpRsp.PushKeyValue(RUNTIME_CORE_STR_PARAM(DEF_CONNECTION_STRING), RUNTIME_CORE_STR_PARAM(DEF_CLOSE_STRING));
    }

    const std::int32_t nBufferLen = rHttpRsp.SdpGetSize();
    if (nBufferLen <= 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Invalid HTTP response size: {}", nBufferLen);
        return SEND_MESSAGE_RESULT::SEND_MESSAGE_FAILED;
    }

    // Use reusable send buffer to avoid allocation in hot path
    if (EnsureSendBuffer(static_cast<std::size_t>(nBufferLen)) != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to ensure send buffer");
        return SEND_MESSAGE_RESULT::SEND_MESSAGE_FAILED;
    }

    const std::size_t nEncoded = rHttpRsp.SdpEncode(GetSendBuffer(), static_cast<std::size_t>(nBufferLen));
    return SendSdpHttpHandlerMessage(GetSendBuffer(), nEncoded);
}

void runtime::CServerHttpHandler::Reset() noexcept
{
    CHttpHandler::Reset();

    m_ServerHttpReq.Clear();
    m_bServiceprocessed = false;
    m_bKeepAliveIdle = true;
    m_bSseActive = false;
    m_bSseFinishing = false;
    m_sseEventQueue.clear();
}

void runtime::CServerHttpHandler::SendHttpException(const std::uint32_t nResultCode) noexcept
{
    CHttpRsp httpRsp;

    httpRsp.GetHttpRspMethodRef().SetVersion(RUNTIME_CORE_STR_PARAM("HTTP/1.1"));
    httpRsp.GetHttpRspMethodRef().SetResultCode(nResultCode);
    SetKeepAlive(false);

    const auto result = SendHttpResponse(httpRsp);
    if (RUNTIME_CORE_UNLIKELY(result != SEND_MESSAGE_RESULT::SEND_MESSAGE_SUCCEED))
    {
        RUNTIME_CORE_RUN_WARNING_LOG("SendHttpException failed, code={}", nResultCode);
    }
}

// ---------------------------------------------------------------------------
// SSE (Server-Sent Events) streaming
// ---------------------------------------------------------------------------

runtime::CServerHttpHandler::SEND_MESSAGE_RESULT runtime::CServerHttpHandler::SendSseHeaders() noexcept
{
    static constexpr char kHeaders[] =
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/event-stream\r\n"
        "Cache-Control: no-cache\r\n"
        "Connection: keep-alive\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "\r\n";
    constexpr std::size_t kLen = sizeof(kHeaders) - 1;

    if (EnsureSendBuffer(kLen) != 0)
    {
        return SEND_MESSAGE_RESULT::SEND_MESSAGE_FAILED;
    }
    std::memcpy(GetSendBuffer(), kHeaders, kLen);
    m_bSseActive = true;
    return SendSdpHttpHandlerMessage(GetSendBuffer(), kLen);
}

runtime::CServerHttpHandler::SEND_MESSAGE_RESULT runtime::CServerHttpHandler::SendSseEvent(
    const char* pData,
    const std::size_t nLen) noexcept
{
    // SSE wire format: "data: <payload>\n\n"
    static constexpr char kPrefix[] = "data: ";
    static constexpr char kSuffix[] = "\n\n";
    constexpr std::size_t kPrefixLen = sizeof(kPrefix) - 1;
    constexpr std::size_t kSuffixLen = sizeof(kSuffix) - 1;
    const std::size_t total = kPrefixLen + nLen + kSuffixLen;

    if (EnsureSendBuffer(total) != 0)
    {
        return SEND_MESSAGE_RESULT::SEND_MESSAGE_FAILED;
    }
    char* buf = GetSendBuffer();
    std::memcpy(buf, kPrefix, kPrefixLen);
    std::memcpy(buf + kPrefixLen, pData, nLen);
    std::memcpy(buf + kPrefixLen + nLen, kSuffix, kSuffixLen);
    return SendSdpHttpHandlerMessage(buf, total);
}

runtime::CServerHttpHandler::SEND_MESSAGE_RESULT runtime::CServerHttpHandler::FinishSseStream() noexcept
{
    static constexpr char kDone[] = "data: [DONE]\n\n";
    constexpr std::size_t kLen = sizeof(kDone) - 1;

    m_bSseFinishing = true;

    if (EnsureSendBuffer(kLen) != 0)
    {
        m_bSseActive = false;
        m_bSseFinishing = false;
        return SEND_MESSAGE_RESULT::SEND_MESSAGE_FAILED;
    }
    std::memcpy(GetSendBuffer(), kDone, kLen);
    auto result = SendSdpHttpHandlerMessage(GetSendBuffer(), kLen);
    if (result == SEND_MESSAGE_RESULT::SEND_MESSAGE_SUCCEED)
    {
        m_bSseActive = false;
        m_bSseFinishing = false;
    }
    return result;
}

void runtime::CServerHttpHandler::QueueSseEvent(std::string sEvent) noexcept
{
    m_sseEventQueue.push_back(std::move(sEvent));
}

runtime::CServerHttpHandler::SEND_MESSAGE_RESULT runtime::CServerHttpHandler::DrainOneSseEvent() noexcept
{
    if (m_sseEventQueue.empty())
    {
        return SEND_MESSAGE_RESULT::SEND_MESSAGE_SUCCEED;
    }

    std::string evt = std::move(m_sseEventQueue.front());
    m_sseEventQueue.pop_front();

    if (EnsureSendBuffer(evt.size()) != 0)
    {
        return SEND_MESSAGE_RESULT::SEND_MESSAGE_FAILED;
    }
    std::memcpy(GetSendBuffer(), evt.data(), evt.size());
    return SendSdpHttpHandlerMessage(GetSendBuffer(), evt.size());
}

/**
 * @brief Parses Content-Type header value and extracts charset
 * @param pBuffer Pointer to Content-Type value string
 * @param nBufferLen Length of the Content-Type value
 *
 * @note Parses format: "type/subtype; charset=utf-8; boundary=..."
 *       Extracts:
 *         - m_strContentType: "type/subtype" (lowercased)
 *         - m_strCharSet: "utf-8" (lowercased, if present)
 *
 * @example
 *   Input: "text/html; charset=UTF-8"
 *   Output: m_strContentType="text/html", m_strCharSet="utf-8"
 */
void runtime::CServerHttpHandler::ParseContentType(const char* pBuffer, const std::size_t nBufferLen) noexcept
{
    // 1. Defensive check: empty or null buffer means clear values
    if (!pBuffer || nBufferLen == 0)
    {
        m_strContentType.Clear();
        m_strCharSet.Clear();
        return;
    }

    // 2. Trim the entire input range (remove leading/trailing spaces or tabs)
    const char* pStart = pBuffer;
    const char* pEnd = pBuffer + nBufferLen;
    while (pStart < pEnd && runtime::isSpace(*pStart))
        ++pStart;
    while (pEnd > pStart && runtime::isSpace(*(pEnd - 1)))
        --pEnd;

    // 3. If nothing remains after trim, clear and return
    if (pStart >= pEnd)
    {
        m_strContentType.Clear();
        m_strCharSet.Clear();
        return;
    }

    // 4. Clear previous values before parsing new header
    m_strContentType.Clear();
    m_strCharSet.Clear();

    // 5. Helper lambda: Trim segment
    auto TrimSegment = [](const char* start, const char* end) -> std::pair<const char*, const char*>
    {
        while (start < end && runtime::isSpace(*start))
        {
            ++start;
        }
        while (end > start && runtime::isSpace(*(end - 1)))
        {
            --end;
        }
        return {start, end};
    };

    static constexpr char CHARSET_KEY[] = "charset";
    static constexpr std::size_t CHARSET_LEN = sizeof(CHARSET_KEY) - 1;

    const char* current = pStart;
    bool hasContentType = false;

    while (current < pEnd)
    {
        const std::size_t remaining = static_cast<std::size_t>(pEnd - current);
        const char* delimiter = static_cast<const char*>(memchr(current, ';', remaining));
        const char* segmentEnd = delimiter ? delimiter : pEnd;

        auto [trimStart, trimEnd] = TrimSegment(current, segmentEnd);
        if (trimStart < trimEnd)
        {
            if (!hasContentType)
            {
                m_strContentType.Assign(trimStart, static_cast<std::size_t>(trimEnd - trimStart));
                m_strContentType.MakeLower();
                hasContentType = true;
            }
            else
            {
                const char* eq = static_cast<const char*>(memchr(trimStart, '=', static_cast<std::size_t>(trimEnd - trimStart)));
                if (eq && eq > trimStart)
                {
                    auto [keyStart, keyEnd] = TrimSegment(trimStart, eq);
                    auto [valueStart, valueEnd] = TrimSegment(eq + 1, trimEnd);

                    if (valueEnd - valueStart >= 2 && *valueStart == '"' && *(valueEnd - 1) == '"')
                    {
                        ++valueStart;
                        --valueEnd;
                    }

                    const std::size_t keyLen = static_cast<std::size_t>(keyEnd - keyStart);
                    if (keyLen == CHARSET_LEN && strncasecmp(keyStart, CHARSET_KEY, CHARSET_LEN) == 0)
                    {
                        if (valueStart < valueEnd)
                        {
                            m_strCharSet.Assign(valueStart, static_cast<std::size_t>(valueEnd - valueStart));
                            m_strCharSet.MakeLower();
                        }
                        return;
                    }
                }
            }
        }

        if (!delimiter)
        {
            break;
        }
        current = delimiter + 1;
    }
}