// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdlib>
#include <cassert>
#include "runtime_core/log.h"
#include <cstring>
#include "runtime_core/protocol/http/http_common.h"
#include "runtime_core/protocol/http/http_handler_base.h"
#include "runtime_core/os/os_socket.h"

namespace
{
    constexpr size_t CRLF_LEN = sizeof("\r\n") - 1;
}

runtime::CHttpHandlerBase::CChunk::CChunk() noexcept
    : m_nChunkSize(0)
    , m_pChunk(nullptr)
    , m_pPrev(nullptr)
    , m_pNext(nullptr)
{
}

runtime::CHttpHandlerBase::CHttpHandlerBase() noexcept
    : m_pBuffer(nullptr)
    , m_pCurBuf(nullptr)
    , m_nBytes(0)
    , m_nContentLength(CONTENT_LENGTH_UNSPECIFIED)
    , m_nAllocatedBufLen(MAX_HEAD_BUF_LEN)
    , m_State(EN_HANDLER_STATE::INIT_STATE)
    , m_bChunkedModule(false)
    , m_bKeepAlive(false)
    , m_pSendBuffer(nullptr)      // Send buffer initialization
    , m_nSendBufSize(0)
{
}

runtime::CHttpHandlerBase::~CHttpHandlerBase() noexcept
{
    if (m_pBuffer)
    {
        std::free(m_pBuffer);
        m_pBuffer = nullptr;
    }

    // Release send buffer
    if (m_pSendBuffer)
    {
        std::free(m_pSendBuffer);
        m_pSendBuffer = nullptr;
        m_nSendBufSize = 0;
    }

    if (m_bChunkedModule)
    {
        ClearChunkQueue(m_queueChunk);
    }
    else
    {
        assert(m_queueChunk.empty());
    }
}

std::int32_t runtime::CHttpHandlerBase::Init() noexcept
{
    if (m_pBuffer)
    {
        return 0;
    }

    m_pBuffer = static_cast<char*>(std::malloc(runtime::CHttpHandlerBase::MAX_HEAD_BUF_LEN + 1));
    if (!m_pBuffer)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to allocate HTTP handler buffer");
        return -1;
    }

    m_nAllocatedBufLen = runtime::CHttpHandlerBase::MAX_HEAD_BUF_LEN;
    m_pCurBuf = m_pBuffer;
    m_State = EN_HANDLER_STATE::INIT_STATE;
    m_nBytes = 0;
    m_nContentLength = CONTENT_LENGTH_UNSPECIFIED;
    m_bChunkedModule = false;

    return 0;
}

void runtime::CHttpHandlerBase::Reset() noexcept
{
    ReleaseBuffer();
    m_pCurBuf = m_pBuffer;
    m_State = EN_HANDLER_STATE::INIT_STATE;
    m_nBytes = 0;
    m_nContentLength = CONTENT_LENGTH_UNSPECIFIED;
    m_bChunkedModule = false;
}

void runtime::CHttpHandlerBase::ReleaseBuffer() noexcept
{
    if (m_bChunkedModule)
    {
        ClearChunkQueue(m_queueChunk);
    }
    else
    {
        assert(m_queueChunk.empty());
    }
}

std::int32_t runtime::CHttpHandlerBase::ProcessReceivedData(const std::size_t nReceivedBytes) noexcept
{
    m_nBytes += nReceivedBytes;

    // Boundary defense: ensure we don't write beyond buffer
    if (m_pBuffer)
    {
        if (m_nBytes > m_nAllocatedBufLen)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Buffer overflow: {} > {}", m_nBytes, m_nAllocatedBufLen);
            OnProcError();
            return -1;
        }
        m_pBuffer[m_nBytes] = 0;
    }

    switch (m_State)
    {
        case EN_HANDLER_STATE::INIT_STATE:
        {
            ReleaseBuffer();
            return HandleParseHttpHeadState();
        }
        case EN_HANDLER_STATE::PARSE_HTTP_HEAD_STATE:
            return HandleParseHttpHeadState();
        case EN_HANDLER_STATE::RECV_BODY_STATE:
            return HandleRecvBodyState();
        case EN_HANDLER_STATE::RECV_HALF_PACKAGE_BODY_STATE:
            return ProcessHalfPackage();
        case EN_HANDLER_STATE::RECV_CHUNKED_BODY_STATE:
            return HandleRecvChunkedBodyState();
        default:
            OnProcError();
            return -1;
    }
}

// ----------------- Protocol state machine (no reads) -----------------

std::int32_t runtime::CHttpHandlerBase::HandleParseHttpHeadState() noexcept
{
    assert(m_pBuffer);
    // no read here; process from buffer
    const std::int32_t nRes = ParseMethod();
    if (nRes == -1)
    {
        RUNTIME_CORE_RUN_WARNING_LOG("Failed to handle the message.");
        OnProcError();
        return -1;
    }
    return nRes; // 0 means success; 1 means more data is needed.
}

std::int32_t runtime::CHttpHandlerBase::HandleRecvBodyState() noexcept
{
    assert(m_nContentLength != CONTENT_LENGTH_UNSPECIFIED);
    assert(m_pCurBuf >= m_pBuffer);
    assert(m_pCurBuf <= m_pBuffer + m_nBytes);

    if (m_nBytes >= m_nContentLength)
    {
        const std::int32_t nRes = OnParseBody(m_pCurBuf, m_nContentLength);
        if (nRes == -1)
        {
            RUNTIME_CORE_RUN_WARNING_LOG("Failed to handle the message.");
            OnProcError();
            return -1;
        }
        return nRes; // 0 means success.
    }
    else
    {
        OnKeepalive();
        return 1; // need more data
    }
}

std::int32_t runtime::CHttpHandlerBase::HandleRecvChunkedBodyState() noexcept
{
    assert(m_pBuffer);
    const std::int32_t nRes = RecvChunkedBody(m_pCurBuf);
    if (nRes == -1)
    {
        RUNTIME_CORE_RUN_WARNING_LOG("Failed to handle the message.");
        OnProcError();
        return -1;
    }
    return nRes; // 0 means success; 1 means more data is needed.
}

std::int32_t runtime::CHttpHandlerBase::ProcessHalfPackage() noexcept
{
    if ((m_nAllocatedBufLen - m_nBytes) < MAX_HEAD_BUF_LEN)
    {
        if (EnlargeBuffer(m_nAllocatedBufLen + MAX_HEAD_BUF_LEN, m_pCurBuf, m_nBytes))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to enlarge buffer");
            OnProcError();
            return -1;
        }
    }

    const std::int32_t nRes = OnContParseNotWholeBody(m_pCurBuf, m_nBytes);
    if (nRes == -1)
    {
        OnProcError();
        return -1;
    }
    return nRes; // 0 means success; 1 means more data is needed.
}

// ----------------- Protocol parsing helpers -----------------

std::int32_t runtime::CHttpHandlerBase::OnParseMethod(HttpBuffer&, HttpBuffer&, HttpBuffer&) noexcept
{
    return 0;
}

std::int32_t runtime::CHttpHandlerBase::OnParseHead(HttpBuffer& rKey, HttpBuffer& rValue) noexcept
{
    if (!strncasecmp(rKey.m_pBuffer, RUNTIME_CORE_STR_PARAM(DEF_CONTENT_LENGTH_STRING)))
    {
        if (rValue.m_pBuffer && rValue.m_nBufferLen > 0)
        {
            std::size_t tempLength = 0;
            auto [ptr, ec] = std::from_chars(rValue.m_pBuffer, rValue.m_pBuffer + rValue.m_nBufferLen, tempLength);
            if (ec != std::errc() || ptr != rValue.m_pBuffer + rValue.m_nBufferLen)
            {
                return -1;
            }
            m_nContentLength = tempLength;
        }
    }
    else if (!strncasecmp(rKey.m_pBuffer, RUNTIME_CORE_STR_PARAM(DEF_TRANSFER_ENCODING_STRING)))
    {
        if (rValue.m_pBuffer)
        {
            if (!strncasecmp(rValue.m_pBuffer, RUNTIME_CORE_STR_PARAM(DEF_CHUNKED_STRING)))
            {
                m_bChunkedModule = true;
            }
        }
    }
    else if (!strncasecmp(rKey.m_pBuffer, RUNTIME_CORE_STR_PARAM(DEF_CONNECTION_STRING)))
    {
        if (rValue.m_pBuffer)
        {
            if (!strncasecmp(rValue.m_pBuffer, RUNTIME_CORE_STR_PARAM(DEF_CLOSE_STRING)))
            {
                m_bKeepAlive = false;
            }
            else if (!strncasecmp(rValue.m_pBuffer, RUNTIME_CORE_STR_PARAM("keep-alive")))
            {
                m_bKeepAlive = true;
            }
        }
    }

    return 0;
}

std::int32_t runtime::CHttpHandlerBase::ParseMethod() noexcept
{
    char* pCurBuf = m_pBuffer;
    HttpBuffer method, uri, version;

    pCurBuf = this->SkipSpaces(pCurBuf);

    if (this->IsEndOfLine(pCurBuf))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Receive HTTP message illegal, lack of first line at http message.");
        return -1;
    }

    if (this->IsBufferEnd(pCurBuf))
    {
        return CheckAndEnlargeBuffer();
    }

    method.m_pBuffer = pCurBuf;
    while ((!isSpace(*pCurBuf)) && (*pCurBuf))
    {
        if (this->IsEndOfLine(pCurBuf))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Receive HTTP message illegal, there is no url at http message.");
            return -1;
        }
        ++pCurBuf;
    }

    if (this->IsBufferEnd(pCurBuf))
    {
        return CheckAndEnlargeBuffer();
    }

    method.m_nBufferLen = static_cast<std::size_t>(pCurBuf - method.m_pBuffer);

    pCurBuf = this->SkipSpaces(++pCurBuf);

    if (this->IsEndOfLine(pCurBuf))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Receive HTTP message illegal, there is no url at http message.");
        return -1;
    }

    if (this->IsBufferEnd(pCurBuf))
    {
        return CheckAndEnlargeBuffer();
    }

    uri.m_pBuffer = pCurBuf;
    while ((!isSpace(*pCurBuf)) && (*pCurBuf))
    {
        if (this->IsEndOfLine(pCurBuf))
        {
            break;
        }
        ++pCurBuf;
    }

    if (this->IsBufferEnd(pCurBuf))
    {
        return CheckAndEnlargeBuffer();
    }

    uri.m_nBufferLen = static_cast<std::size_t>(pCurBuf - uri.m_pBuffer);

    if (!this->IsEndOfLine(pCurBuf))
    {
        ++pCurBuf;
    }

    pCurBuf = this->SkipSpaces(pCurBuf);

    if (this->IsEndOfLine(pCurBuf))
    {
        pCurBuf += CRLF_LEN;

        if (this->IsBufferEnd(pCurBuf))
        {
            return CheckAndEnlargeBuffer();
        }

        if (this->OnParseMethod(method, uri, version))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Invoke subclass OnParseMethod failed.");
            return -1;
        }
        return ParseHead(pCurBuf);
    }

    if (*pCurBuf)
    {
        char* pTemp = pCurBuf;
        while (*pTemp && !this->IsEndOfLine(pTemp))
        {
            ++pTemp;
        }

        if (this->IsEndOfLine(pTemp))
        {
            version.m_pBuffer = pCurBuf;
            version.m_nBufferLen = static_cast<std::size_t>(pTemp - pCurBuf);
            pCurBuf = pTemp + CRLF_LEN;

            if (OnParseMethod(method, uri, version))
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Invoke subclass OnParseMethod failed.");
                return -1;
            }
            return ParseHead(pCurBuf);
        }
        else
        {
            return CheckAndEnlargeBuffer();
        }
    }

    return CheckAndEnlargeBuffer();
}

std::int32_t runtime::CHttpHandlerBase::ParseHead(char* pCurBuf) noexcept
{
    pCurBuf = SkipSpaces(pCurBuf);

    if (this->IsEndOfLine(pCurBuf))
    {
        pCurBuf += CRLF_LEN;
        return this->RecvBody(pCurBuf);
    }

    HttpBuffer key, value;
    for (;;)
    {
        int parseResult = ParseLine(key, value, pCurBuf);
        switch (parseResult)
        {
            case 0:
                break;
            case 1:
                return CheckAndEnlargeBuffer();
            default:
            {
                std::size_t remainingBufLen = 0;
                if (pCurBuf >= m_pBuffer)
                {
                    std::size_t offset = static_cast<std::size_t>(pCurBuf - m_pBuffer);
                    if (offset < m_nAllocatedBufLen)
                    {
                        remainingBufLen = m_nAllocatedBufLen - offset;
                    }
                }
                std::size_t displayLen = std::min(static_cast<std::size_t>(30), strnlen(pCurBuf, remainingBufLen));
                RUNTIME_CORE_RUN_ERROR_LOG("Failed to parse HTTP header: '{}'", std::string(pCurBuf, displayLen));
                return -1;
            }
        }

        if (this->OnParseHead(key, value) != 0)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to process HTTP header");
            return -1;
        }

        pCurBuf = this->SkipSpaces(pCurBuf);
        if (this->IsBufferEnd(pCurBuf))
        {
            break;
        }
        if (this->IsEndOfLine(pCurBuf))
        {
            pCurBuf += CRLF_LEN;
            return RecvBody(pCurBuf);
        }
    }

    return this->CheckAndEnlargeBuffer();
}

std::int32_t runtime::CHttpHandlerBase::RecvBody(char* pCurBuf) noexcept
{
    if (m_bChunkedModule)
    {
        m_pCurBuf = pCurBuf;
        return RecvChunkedBody(pCurBuf);
    }

    if (m_nContentLength > 0)
    {
        const std::size_t nBytes = static_cast<std::size_t>((m_pBuffer + m_nBytes) - pCurBuf);
        if (nBytes >= m_nContentLength)
        {
            return OnParseBody(pCurBuf, m_nContentLength);
        }

        if (m_nContentLength > m_nAllocatedBufLen)
        {
            if (EnlargeBuffer(m_nContentLength, pCurBuf, nBytes))
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Failed to enlarge buffer to {} bytes", m_nContentLength);
                return -1;
            }
        }
        else
        {
            if (nBytes > 0)
            {
                std::memmove(m_pBuffer, pCurBuf, nBytes);
                m_pBuffer[nBytes] = 0;
            }
            m_nBytes = nBytes;
            m_pCurBuf = m_pBuffer;
        }

        m_State = EN_HANDLER_STATE::RECV_BODY_STATE;
        return 1;
    }

    if (m_nContentLength == CONTENT_LENGTH_UNSPECIFIED)
    {
        const std::size_t nBytes = static_cast<std::size_t>((m_pBuffer + m_nBytes) - pCurBuf);
        std::int32_t nRes = 0;
        if (nBytes > 0)
        {
            nRes = OnParseNotWholeBody(pCurBuf, nBytes);
        }
        else
        {
            nRes = OnParseNotWholeBody(nullptr, 0);
        }

        if (nRes == 1)
        {
            if (nBytes > 0)
            {
                std::memmove(m_pBuffer, pCurBuf, nBytes);
                m_pBuffer[nBytes] = 0;
            }
            m_nBytes = nBytes;
            m_pCurBuf = m_pBuffer;
            m_State = EN_HANDLER_STATE::RECV_HALF_PACKAGE_BODY_STATE;
            return 1;
        }
        return nRes;
    }

    return OnNoBodyProc();
}

std::int32_t runtime::CHttpHandlerBase::RecvChunkedBody(char* pCurBuf) noexcept
{
    assert(pCurBuf == m_pCurBuf);
    assert(pCurBuf >= m_pBuffer);

    char* pLastChunk = nullptr;
    std::size_t nLastChunkLen = 0;
    std::size_t nChunkLen = 0;

    std::size_t mTotalChunkSize = 0;
    for (CChunk* pChunk : m_queueChunk)
    {
        mTotalChunkSize += pChunk->m_nChunkSize;
    }

    while (this->IsEndOfLine(pCurBuf))
    {
        pCurBuf += RUNTIME_CORE_STR_LEN("\r\n");
    }

    if (this->IsBufferEnd(pCurBuf))
    {
        if (PrepareForRecvChunk(pLastChunk, nLastChunkLen, pCurBuf) != 0)
        {
            return -1;
        }
        return 1;
    }

    for (;;)
    {
        char* pChunkData = FindCRLF(pCurBuf);
        if (!pChunkData)
        {
            if (PrepareForRecvChunk(pLastChunk, nLastChunkLen, pCurBuf) != 0)
            {
                return -1;
            }
            return 1;
        }

        auto [ptr, ec] = std::from_chars(pCurBuf, pChunkData, nChunkLen, 16);
        if (ec != std::errc() || ptr == pCurBuf)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to parse chunk size");
            return -1;
        }

        if (nChunkLen == 0)
        {
            if (pLastChunk || (!m_queueChunk.empty()))
            {
                break;
            }
            return OnNoBodyProc();
        }

        mTotalChunkSize += nChunkLen;

        if ((pChunkData + nChunkLen) > (m_pBuffer + m_nBytes))
        {
            assert(pCurBuf >= m_pBuffer);
            assert(pCurBuf <= (m_pBuffer + m_nBytes));

            if (nChunkLen >= m_nAllocatedBufLen)
            {
                if (pLastChunk)
                {
                    if (!PushChunk(m_queueChunk, pLastChunk, nLastChunkLen))
                    {
                        RUNTIME_CORE_RUN_ERROR_LOG("Failed to push chunk before buffer enlargement");
                        return -1;
                    }
                }
                if (EnlargeBuffer(nChunkLen + EXTEND_CHUNKED_SIZE, pCurBuf, static_cast<std::size_t>(m_pBuffer + m_nBytes - pCurBuf)))
                {
                    RUNTIME_CORE_RUN_ERROR_LOG("Failed to enlarge buffer to {} bytes", nChunkLen + EXTEND_CHUNKED_SIZE);
                    return -1;
                }

                m_State = EN_HANDLER_STATE::RECV_CHUNKED_BODY_STATE;
            }
            else
            {
                if (PrepareForRecvChunk(pLastChunk, nLastChunkLen, pCurBuf) != 0)
                {
                    return -1;
                }
            }
            return 1;
        }

        if (pLastChunk)
        {
            if (!PushChunk(m_queueChunk, pLastChunk, nLastChunkLen))
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Failed to push previous chunk");
                return -1;
            }
        }

        pLastChunk = pChunkData;
        nLastChunkLen = nChunkLen;
        pCurBuf = pChunkData + nChunkLen;
        pCurBuf = FindCRLF(pCurBuf);
        if (!pCurBuf)
        {
            if (PrepareForRecvChunk(pLastChunk, nLastChunkLen, pChunkData + nChunkLen) != 0)
            {
                return -1;
            }
            return 1;
        }
    }

    if (m_queueChunk.empty())
    {
        return OnParseBody(pLastChunk, nLastChunkLen);
    }

    const auto pBody = static_cast<char*>(std::malloc(mTotalChunkSize + 1));
    if (!pBody)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to allocate HTTP chunked body buffer, size={}", mTotalChunkSize + 1);
        return -1;
    }

    nChunkLen = 0;
    while (!m_queueChunk.empty())
    {
        CChunk* pChunk = m_queueChunk.front();
        m_queueChunk.pop_front();
        std::memcpy(pBody + nChunkLen, pChunk->m_pChunk, pChunk->m_nChunkSize);
        nChunkLen += pChunk->m_nChunkSize;
        assert(nChunkLen <= mTotalChunkSize);
        std::free(pChunk->m_pChunk);
        delete pChunk;
    }

    if (pLastChunk)
    {
        assert(nLastChunkLen > 0);
        std::memcpy(pBody + nChunkLen, pLastChunk, nLastChunkLen);
        assert((nChunkLen + nLastChunkLen) == mTotalChunkSize);
        pBody[mTotalChunkSize] = 0;
    }

    int result = OnParseBody(pBody, mTotalChunkSize);
    std::free(pBody);
    return result ? -1 : 0;
}

bool runtime::CHttpHandlerBase::PushChunk(std::deque<CChunk*>& rChunkQueue, const char* pChunkData, const std::size_t nChunkDataLen) noexcept
{
    assert(nChunkDataLen > 0);
    assert(pChunkData);

    const auto pChunk = new (std::nothrow) CChunk();
    if (!pChunk)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to allocate CChunk");
        return false;
    }

    pChunk->m_pChunk = static_cast<char*>(std::malloc(nChunkDataLen));
    if (!pChunk->m_pChunk)
    {
        delete pChunk;
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to allocate chunk data buffer of {} bytes", nChunkDataLen);
        return false;
    }

    std::memcpy(pChunk->m_pChunk, pChunkData, nChunkDataLen);
    pChunk->m_nChunkSize = nChunkDataLen;
    rChunkQueue.push_back(pChunk);
    return true;
}

void runtime::CHttpHandlerBase::ClearChunkQueue(std::deque<CChunk*>& rChunkQueue) noexcept
{
    while (!rChunkQueue.empty())
    {
        CChunk* pChunk = rChunkQueue.front();
        rChunkQueue.pop_front();
        assert(pChunk->m_pChunk);
        std::free(pChunk->m_pChunk);
        delete pChunk;
    }
}

std::int32_t runtime::CHttpHandlerBase::OnNoBodyProc() noexcept
{
    return -1;
}

std::int32_t runtime::CHttpHandlerBase::OnParseBody([[maybe_unused]] char* pBuffer, [[maybe_unused]] std::size_t nBufferLen) noexcept
{
    return 0;
}

std::int32_t runtime::CHttpHandlerBase::OnParseNotWholeBody([[maybe_unused]] char* pBuffer, [[maybe_unused]] std::size_t nBufferLen) noexcept
{
    return 0;
}

std::int32_t runtime::CHttpHandlerBase::OnContParseNotWholeBody([[maybe_unused]] char* pBuffer, [[maybe_unused]] std::size_t nBufferLen) noexcept
{
    return 0;
}

void runtime::CHttpHandlerBase::OnKeepalive() noexcept
{
}

std::int32_t runtime::CHttpHandlerBase::CheckAndEnlargeBuffer() noexcept
{
    assert(m_nAllocatedBufLen >= runtime::CHttpHandlerBase::MAX_HEAD_BUF_LEN);
    assert(m_nBytes <= m_nAllocatedBufLen);

    if (m_nBytes >= m_nAllocatedBufLen)
    {
        return EnlargeBuffer(m_nAllocatedBufLen + MAX_HEAD_BUF_LEN, m_pBuffer, m_nBytes);
    }

    m_State = EN_HANDLER_STATE::PARSE_HTTP_HEAD_STATE;
    return 1;
}

std::int32_t runtime::CHttpHandlerBase::EnlargeBuffer(const std::size_t nNewSize, const char* pBuf, const std::size_t nBytes) noexcept
{
    [[maybe_unused]] const std::size_t nOldAllocatedBufLen = m_nAllocatedBufLen;
    if (nBytes > nNewSize)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("EnlargeBuffer invalid arguments: nBytes({}) > nNewSize({})", nBytes, nNewSize);
        return -1;
    }
    if (nNewSize > std::numeric_limits<std::size_t>::max() - 1)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("EnlargeBuffer size overflow: nNewSize too large");
        return -1;
    }

    if (const auto pBodyBuf = static_cast<char*>(std::malloc(nNewSize + 1)))
    {
        m_nAllocatedBufLen = nNewSize;
        if (nBytes > 0)
        {
            std::memcpy(pBodyBuf, pBuf, nBytes);
            pBodyBuf[nBytes] = 0;
        }
        m_nBytes = nBytes;
        std::free(m_pBuffer);
        m_pBuffer = pBodyBuf;
        m_pCurBuf = pBodyBuf;
    }
    else
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to allocate HTTP body buffer, size={}", nNewSize + 1);
        return -1;
    }
    return 0;
}

std::int32_t runtime::CHttpHandlerBase::PrepareForRecvChunk(const char* pLastChunk, const std::size_t nLastChunkLen, const char* pCurBuf) noexcept
{
    if (pLastChunk)
    {
        if (!PushChunk(m_queueChunk, pLastChunk, nLastChunkLen))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to push chunk during prepare");
            return -1;
        }
    }

    assert(pCurBuf >= m_pCurBuf);
    assert(m_pBuffer + m_nBytes >= pCurBuf);

    const std::size_t nBytes = static_cast<std::size_t>(m_pBuffer + m_nBytes - pCurBuf);
    if (nBytes > 0)
    {
        std::memmove(m_pBuffer, pCurBuf, nBytes);
    }
    m_pCurBuf = m_pBuffer;
    m_nBytes = nBytes;
    m_State = EN_HANDLER_STATE::RECV_CHUNKED_BODY_STATE;
    return 0;
}

// ----------------- Protocol-layer send -----------------

runtime::CHttpHandlerBase::SEND_MESSAGE_RESULT runtime::CHttpHandlerBase::SendSdpHttpHandlerMessage(char* const pMessage, const std::size_t nMessageLen) noexcept
{
    ReleaseBuffer();

    if (!pMessage || nMessageLen == 0)
    {
        RUNTIME_CORE_RUN_WARNING_LOG("IsEmpty message provided");
        return SEND_MESSAGE_RESULT::SEND_MESSAGE_FAILED;
    }

    const runtime::socket::s_size_t nByte = DoActualSend(pMessage, nMessageLen);

    if (-1 == nByte || 0 == nByte)
    {
        RUNTIME_CORE_RUN_WARNING_LOG("Failed to send the message.");
        return SEND_MESSAGE_RESULT::SEND_MESSAGE_FAILED;
    }

    if (nByte == runtime::socket::NET_IO_WOULD_BLOCK)
    {
        m_nBytes = nMessageLen;
        if (!m_pBuffer || m_nBytes > m_nAllocatedBufLen)
        {
            if (EnlargeBuffer(m_nBytes, pMessage, m_nBytes))
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Failed to enlarge buffer to {} bytes", m_nBytes);
                return SEND_MESSAGE_RESULT::SEND_MESSAGE_FAILED;
            }
        }
        else
        {
            std::memcpy(m_pBuffer, pMessage, m_nBytes);
            m_pCurBuf = m_pBuffer;
        }
        return SEND_MESSAGE_RESULT::SEND_MESSAGE_WAITING;
    }

    if (nByte == static_cast<runtime::socket::s_size_t>(nMessageLen))
    {
        m_nBytes = 0;
        m_pCurBuf = m_pBuffer;
        return SEND_MESSAGE_RESULT::SEND_MESSAGE_SUCCEED;
    }
    else if (nByte < static_cast<runtime::socket::s_size_t>(nMessageLen))
    {
        const std::size_t nBytes = nMessageLen - static_cast<std::size_t>(nByte);
        m_nBytes = nBytes;
        if (!m_pBuffer || nBytes > m_nAllocatedBufLen)
        {
            if (EnlargeBuffer(m_nBytes, pMessage + nByte, nBytes))
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Failed to enlarge buffer to {} bytes", m_nBytes);
                return SEND_MESSAGE_RESULT::SEND_MESSAGE_FAILED;
            }
        }
        else
        {
            std::memcpy(m_pBuffer, pMessage + nByte, nBytes);
            m_pCurBuf = m_pBuffer;
        }

        return SEND_MESSAGE_RESULT::SEND_MESSAGE_WAITING;
    }
    else
    {
        RUNTIME_CORE_RUN_ERROR_LOG("DoActualSend returned more bytes than requested: sent {} of {} bytes", nByte, nMessageLen);
        return SEND_MESSAGE_RESULT::SEND_MESSAGE_FAILED;
    }
}

/**
 * Ensure send buffer has sufficient capacity
 *
 * Manages a reusable send buffer to avoid allocations in the hot path.
 * Uses a growth strategy to balance memory usage and reallocation frequency.
 *
 * @param nRequired Minimum required buffer size
 * @return 0 on success, -1 on allocation failure
 */
std::int32_t runtime::CHttpHandlerBase::EnsureSendBuffer(const std::size_t nRequired) noexcept
{
    if (nRequired == 0)
    {
        return 0;
    }

    // Buffer already sufficient
    if (m_nSendBufSize >= nRequired)
    {
        return 0;
    }

    // Calculate new size with growth strategy
    std::size_t nNewSize = m_nSendBufSize;
    if (nNewSize == 0)
    {
        // Initial allocation: at least 4KB or required size
        nNewSize = std::max(nRequired, static_cast<std::size_t>(4096));
    }
    else
    {
        // Growth strategy: 1.5x until sufficient
        while (nNewSize < nRequired)
        {
            const std::size_t nNextSize = nNewSize + (nNewSize >> 1); // 1.5x
            if (nNextSize <= nNewSize) // Overflow check
            {
                nNewSize = nRequired;
                break;
            }
            nNewSize = nNextSize;
        }
    }

    // Reallocate buffer
    char* pNew = static_cast<char*>(std::realloc(m_pSendBuffer, nNewSize));

    if (!pNew)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to allocate send buffer: required {} bytes", nNewSize);
        return -1;
    }

    m_pSendBuffer = pNew;
    m_nSendBufSize = nNewSize;

    return 0;
}
