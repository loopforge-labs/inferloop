// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/utils/string_utils.h"
#include "runtime_core/log.h"
#include "runtime_core/protocol/http/http_common.h"

runtime::CHttpReq::~CHttpReq() noexcept = default;

std::int32_t runtime::CHttpReq::SdpGetSize() noexcept
{
    const std::size_t total = m_HttpReqMethod.GetMethodNameRef().Size() + 1 + m_HttpReqMethod.GetURLRef().Size() + 1 + m_HttpReqMethod.GetVersionRef().Size() + RUNTIME_CORE_STR_LEN("\r\n") + BaseGetSize();

    if (total > static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("HTTP request size too large: {}", total);
        return -1;
    }
    return static_cast<std::int32_t>(total);
}

std::size_t runtime::CHttpReq::SdpEncode(char* pBuffer) noexcept
{
    char* pTemp = pBuffer;

    AddString(pTemp, m_HttpReqMethod.GetMethodNameRef());
    AddChar(pTemp, ' ');

    AddString(pTemp, m_HttpReqMethod.GetURLRef());
    AddChar(pTemp, ' ');

    AddString(pTemp, m_HttpReqMethod.GetVersionRef());
    std::memcpy(pTemp, "\r\n", sizeof("\r\n")-1); pTemp += sizeof("\r\n")-1;

    BaseEncode(pTemp);

    return static_cast<std::size_t>(pTemp - pBuffer);
}

runtime::CClientHttpReq::CClientHttpReq() noexcept
    : m_strCharset(RUNTIME_CORE_STR_PARAM("UTF-8"))
    , m_pUrlProc(nullptr)
    , m_handle(RUNTIME_CORE_INVALID_HANDLE)
    , m_nTimeoutValue(EN_DEFAULT_TIMEOUT_VALUE)
    , m_nConnectTimeoutValue(EN_DEFAULT_TIMEOUT_VALUE)
    , m_nKeepAlive(-1)
    , m_nReconnectNum(EN_DEFAULT_RECONNECT_NUM)
    , m_bHttpVersion11(true)
{
}

runtime::CClientHttpReq::~CClientHttpReq() noexcept = default;

bool runtime::CClientHttpReq::IsKeepAlive() const noexcept
{
    if (m_nKeepAlive == -1)
    {
        if (m_bHttpVersion11)
        {
            return true;
        }
        return false;
    }
    if (m_nKeepAlive == 0)
    {
        return false;
    }
    return true;
}

runtime::CHttpRsp::~CHttpRsp() noexcept = default;

std::int32_t runtime::CHttpRsp::SdpGetSize() noexcept
{
    std::size_t total = 0;
    if (m_HttpRspMethod.GetVersionRef().isEmpty())
    {
        total = m_HttpRspMethod.GetResultStringRef().Size() + RUNTIME_CORE_STR_LEN("\r\n") + BaseGetSize();
    }
    else
    {
        total = m_HttpRspMethod.GetVersionRef().Size() + 1 + runtime::getNumLength(m_HttpRspMethod.GetResultCode()) + 1 + m_HttpRspMethod.GetResultStringRef().Size() + RUNTIME_CORE_STR_LEN("\r\n") + BaseGetSize();
    }

    if (total > static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("HTTP response size too large: {}", total);
        return -1;
    }
    return static_cast<std::int32_t>(total);
}

std::size_t runtime::CHttpRsp::SdpEncode(char* pBuffer, const size_t nLen) noexcept
{
    char* pTemp = pBuffer;

    if (!m_HttpRspMethod.GetVersionRef().isEmpty())
    {
        AddString(pTemp, m_HttpRspMethod.GetVersionRef());
        AddChar(pTemp, ' ');

        AddNumber(pTemp, nLen, m_HttpRspMethod.GetResultCode());
        AddChar(pTemp, ' ');
    }

    AddString(pTemp, m_HttpRspMethod.GetResultStringRef());
    std::memcpy(pTemp, "\r\n", sizeof("\r\n")-1); pTemp += sizeof("\r\n")-1;

    BaseEncode(pTemp);

    return static_cast<std::size_t>(pTemp - pBuffer);
}

/**
 * Find CRLF sequence in HTTP message
 *
 * Safely finds the standard HTTP line terminator (CRLF) in a buffer
 * and returns a pointer to the position after it.
 *
 * @param pBuffer Pointer to buffer to search in
 * @return Pointer to position after CRLF if found, nullptr otherwise
 */
char* runtime::FindCRLF(char* pBuffer) noexcept
{
    // Validate input
    if (!pBuffer)
    {
        return nullptr;
    }

    // Find carriage return
    char* cr = strchr(pBuffer, '\r');
    if (!cr || *(cr + 1) == '\0')
    {
        return nullptr; // No CR or CR is last character
    }

    // Check for line feed
    if (*(cr + 1) != '\n')
    {
        return nullptr; // CR not followed by LF
    }

    // Return position after CRLF
    return cr + 2;
}

char* runtime::FindCRLFLWS(char* pBuffer) noexcept
{
    // Input validation
    if (!pBuffer)
    {
        return nullptr;
    }

    char* current = pBuffer;

    // Iterative implementation to replace recursion
    while (true)
    {
        // Find next carriage return
        current = strchr(current, '\r');
        if (!current)
        {
            return nullptr; // No CR found
        }

        // Check if we have at least one character after CR
        if (*(current + 1) == '\0')
        {
            return nullptr; // Buffer ends with CR, incomplete
        }

        // Check for LF
        if (*(current + 1) != '\n')
        {
            current++; // Skip this CR and continue searching
            continue;
        }

        // Check if we have at least one character after CRLF
        if (*(current + 2) == '\0')
        {
            return current + 2; // End of header found (end of buffer)
        }

        // Check for folded line (whitespace after CRLF)
        if (*(current + 2) == ' ' || *(current + 2) == '\t')
        {
            // Skip CRLF + whitespace and continue looking
            current += 3;
            continue;
        }

        // Found CRLF not followed by whitespace - end of header
        return current + 2;
    }
}

/**
 * @brief Parse a single HTTP header line into key and value components
 *
 * This function parses an HTTP header line of the format "Key: Value"
 * and extracts the key and value parts. It handles folded header lines
 * according to RFC 2616.
 *
 * @param rKey Reference to buffer that will hold the key
 * @param rValue Reference to buffer that will hold the value
 * @param pBuf Pointer to the current position in the HTTP message buffer
 *             (will be updated to point after the parsed line)
 * @return 0 on success, 1 if line is incomplete, -1 on format error
 */
std::int32_t runtime::ParseLine(HttpBuffer& rKey, HttpBuffer& rValue, char*& pBuf) noexcept
{
    // Add input validation
    if (!pBuf)
    {
        return -1; // Or another error code for invalid input
    }

    // Set key buffer to start at current position
    rKey.m_pBuffer = pBuf;

    // Find the colon separator
    while (*pBuf && *pBuf != ':')
    {
        if (IS_END_OF_LINE(pBuf))
        {
            return -1; // Invalid format - end of line before colon
        }
        ++pBuf;
    }

    // Check if we reached end of string without finding a colon
    if (!(*pBuf))
    {
        return 1; // Incomplete line
    }

    // Calculate key length
    rKey.m_nBufferLen = static_cast<std::size_t>(pBuf - rKey.m_pBuffer);

    // Move past the colon
    ++pBuf;

    // Skip leading whitespace in value
    while (runtime::isSpace(*pBuf))
    {
        ++pBuf;
    }

    // Handle empty value case
    if (IS_END_OF_LINE(pBuf))
    {
        rValue.m_pBuffer = nullptr;
        rValue.m_nBufferLen = 0;
        pBuf += RUNTIME_CORE_STR_LEN("\r\n");
        return 0; // Successfully parsed
    }

    // Check if we reached end of string
    if (!(*pBuf))
    {
        return 1; // Incomplete line
    }

    // Set value buffer and find its end
    rValue.m_pBuffer = pBuf;
    char* pTemp = FindCRLFLWS(pBuf);
    if (pTemp)
    {
        // Calculate value length and update buffer position
        rValue.m_nBufferLen = static_cast<std::size_t>(pTemp - pBuf) - RUNTIME_CORE_STR_LEN("\r\n");
        pBuf = pTemp;
        return 0; // Successfully parsed
    }

    return 1; // Incomplete line
}

/**
 * @brief Sets the HTTP response status code and corresponding reason phrase
 *
 * This function maps HTTP status codes to their standard reason phrases
 * according to RFC 7231, RFC 2616, and other HTTP specifications.
 * For unrecognized codes, it assigns a generic phrase based on the code series.
 *
 * @param nResultCode The HTTP status code to set (100-599)
 * @see https://tools.ietf.org/html/rfc7231#section-6
 */
void runtime::CHttpRspMethod::SetResultCode(const std::uint32_t nResultCode) noexcept
{
    // Store the numeric code
    m_nResultCode = nResultCode;

    // Validate the status code range
    if (nResultCode < 100 || nResultCode > 599)
    {
        m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Invalid Status Code"));
        return;
    }

    switch (nResultCode)
    {
        case 100:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Continue"));
            break;
        case 101:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Switching Protocols"));
            break;
        case 200:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("OK"));
            break;
        case 201:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Created"));
            break;
        case 202:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Accepted"));
            break;
        case 203:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Non-Authoritative Information"));
            break;
        case 204:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("No Content"));
            break;
        case 205:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Reset Content"));
            break;
        case 206:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Partial Content"));
            break;
        case 300:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Multiple Choices"));
            break;
        case 301:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Moved Permanently"));
            break;
        case 302:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Found"));
            break;
        case 303:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("See Other"));
            break;
        case 304:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Not Modified"));
            break;
        case 305:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Use Proxy"));
            break;
        case 307:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Temporary Redirect"));
            break;
        case 400:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Bad Request"));
            break;
        case 401:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Unauthorized"));
            break;
        case 402:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Payment Required"));
            break;
        case 403:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Forbidden"));
            break;
        case 404:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Not Found"));
            break;
        case 405:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Method Not Allowed"));
            break;
        case 406:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Not Acceptable"));
            break;
        case 407:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Proxy Authentication Required"));
            break;
        case 408:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Request Time-out"));
            break;
        case 409:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Conflict"));
            break;
        case 410:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Gone"));
            break;
        case 411:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Length Required"));
            break;
        case 412:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Precondition Failed"));
            break;
        case 413:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Request Entity Too Large"));
            break;
        case 414:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Request-URI Too Large"));
            break;
        case 415:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Unsupported Media Type"));
            break;
        case 416:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Requested range not satisfiable"));
            break;
        case 417:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Expectation Failed"));
            break;
        case 500:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Internal Server Error"));
            break;
        case 501:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Not Implemented"));
            break;
        case 502:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Bad Gateway"));
            break;
        case 503:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Service Unavailable"));
            break;
        case 504:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Gateway Time-out"));
            break;
        case 505:
            m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("HTTP Version not supported"));
            break;
        default:
            // Format unknown codes based on their series
            if (nResultCode >= 100 && nResultCode < 200)
            {
                m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Unknown Informational Status"));
            }
            else if (nResultCode >= 200 && nResultCode < 300)
            {
                m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Unknown Success Status"));
            }
            else if (nResultCode >= 300 && nResultCode < 400)
            {
                m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Unknown Redirection Status"));
            }
            else if (nResultCode >= 400 && nResultCode < 500)
            {
                m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Unknown Client Error Status"));
            }
            else if (nResultCode >= 500 && nResultCode < 600)
            {
                m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Unknown Server Error Status"));
            }
            else
            {
                m_strResultString.Assign(RUNTIME_CORE_STR_PARAM("Invalid Status Code"));
            }
            break;
    }
}

void runtime::CHttpReqMethod::SetMethodName(const EN_HTTP_METHOD nHttpMethod) noexcept
{
    switch (nHttpMethod)
    {
        case EN_HTTP_METHOD::POST_METHOD:
        {
            m_strMethodName.Assign(RUNTIME_CORE_STR_PARAM(DEF_POST_METHOD));
        }
        break;
        case EN_HTTP_METHOD::GET_METHOD:
        {
            m_strMethodName.Assign(RUNTIME_CORE_STR_PARAM(DEF_GET_METHOD));
        }
        break;
        case EN_HTTP_METHOD::PUT_METHOD:
        {
            m_strMethodName.Assign(RUNTIME_CORE_STR_PARAM(DEF_PUT_METHOD));
        }
        break;
        case EN_HTTP_METHOD::DELETE_METHOD:
        {
            m_strMethodName.Assign(RUNTIME_CORE_STR_PARAM(DEF_DELETE_METHOD));
        }
        break;
        case EN_HTTP_METHOD::OPTIONS_METHOD:
        {
            m_strMethodName.Assign(RUNTIME_CORE_STR_PARAM(DEF_OPTIONS_METHOD));
        }
        break;
        default:
        {
            m_strMethodName.Assign(RUNTIME_CORE_STR_PARAM(DEF_POST_METHOD));
        }
    }
}

runtime::CServerHttpReq::~CServerHttpReq() noexcept = default;