// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cassert>
#include "runtime_core/log.h"
#include "runtime_core/protocol/http/http_common.h"
#include "runtime_core/protocol/http/http_common_def.h"
#include "runtime_core/protocol/http/http_base.h"

runtime::CHttpBase::CHttpBase() noexcept
    : m_bChunked(false)
{
}

runtime::CHttpBase::~CHttpBase()
{
    assert(!m_Body.GetBuffer());
    assert(0 == m_Body.GetSize());
}

void runtime::CHttpBase::PushKeyValue(const char* pszKey, const std::size_t nKey, const char* pszValue, const std::size_t nValue) noexcept
{
    m_sKeyValue.Append(pszKey, nKey);
    m_sKeyValue.Append(RUNTIME_CORE_STR_PARAM(": "));
    m_sKeyValue.Append(pszValue, nValue);
    m_sKeyValue.Append(RUNTIME_CORE_STR_PARAM("\r\n"));
}

std::size_t runtime::CHttpBase::BaseGetSize() noexcept
{
    if (m_bChunked)
    {
        PushKeyValue(RUNTIME_CORE_STR_PARAM(DEF_TRANSFER_ENCODING_STRING), RUNTIME_CORE_STR_PARAM(DEF_CHUNKED_STRING));
    }
    else
    {
        RuntimeString sBodySize;
        if (m_Body.GetBuffer())
        {
            assert(m_Body.GetSize() > 0);
            sBodySize = m_Body.GetSize();
        }
        else
        {
            sBodySize = 0;
        }

        PushKeyValue(RUNTIME_CORE_STR_PARAM(DEF_CONTENT_LENGTH_STRING), sBodySize);
    }

    std::size_t nSize = m_sKeyValue.Size();

    nSize += RUNTIME_CORE_STR_LEN("\r\n");

    if (m_bChunked)
    {
        nSize += STORE_CHUNKED_BUFFER_INFO_LEN;
    }

    if (m_Body.GetBuffer())
    {
        nSize += m_Body.GetSize();
    }

    return nSize;
}

void runtime::CHttpBase::PushKeyValue(const RuntimeString& rStrKey, const RuntimeString& rStrValue) noexcept
{
    m_sKeyValue += rStrKey;
    m_sKeyValue.Append(": ", 2);
    m_sKeyValue += rStrValue;
    m_sKeyValue.Append("\r\n", 2);
}

// ... existing code ...
void runtime::CHttpBase::BaseEncode(char*& pBuffer) const noexcept
{
    // Add headers
    AddString(pBuffer, m_sKeyValue);
    RUNTIME_CORE_ADD_STRING(pBuffer, "\r\n"); // End of headers

    // Handle body content
    if (m_bChunked)
    {
        if (m_Body.GetBuffer() && m_Body.GetSize() > 0)
        {
            // Add chunk size header
            {
                char hexBuf[32];
                auto [ptr, ec] = std::to_chars(hexBuf, hexBuf + sizeof(hexBuf) - 3, m_Body.GetSize(), 16);
                if (ec == std::errc())
                {
                    *ptr++ = '\r';
                    *ptr++ = '\n';
                    const std::ptrdiff_t n = ptr - hexBuf;
                    std::memcpy(pBuffer, hexBuf, static_cast<std::size_t>(n));
                    pBuffer += n;
                }
                else
                {
                    RUNTIME_CORE_RUN_ERROR_LOG("Failed to format chunk size");
                    return;
                }
            }
            // Copy body content
            std::memcpy(pBuffer, m_Body.GetBuffer(), m_Body.GetSize());
            pBuffer += m_Body.GetSize();
            RUNTIME_CORE_ADD_STRING(pBuffer, "\r\n"); // CRLF after chunk data
        }
        // Add final chunk marker (0-length chunk)
        RUNTIME_CORE_ADD_STRING(pBuffer, "0\r\n");
        // Add final CRLF to terminate chunked body
        RUNTIME_CORE_ADD_STRING(pBuffer, "\r\n");
    }
    else // Not chunked
    {
        if (m_Body.GetBuffer() && m_Body.GetSize() > 0)
        {
            // Copy body content
            std::memcpy(pBuffer, m_Body.GetBuffer(), m_Body.GetSize());
            pBuffer += m_Body.GetSize();
        }
    }
}