// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

// moved to http_handler_base.cpp

inline char* runtime::CHttpHandlerBase::GetWritePtr() noexcept
{
    return m_pBuffer ? (m_pBuffer + m_nBytes) : nullptr;
}

inline std::size_t runtime::CHttpHandlerBase::GetWritableSize() const noexcept
{
    return (m_nAllocatedBufLen > m_nBytes) ? (m_nAllocatedBufLen - m_nBytes) : 0U;
}

inline void runtime::CHttpHandlerBase::SetKeepAlive(const bool bKeepAlive) noexcept
{
    m_bKeepAlive = bKeepAlive;
}

inline bool runtime::CHttpHandlerBase::IsKeepAlive() const noexcept
{
    return m_bKeepAlive;
}

inline bool runtime::CHttpHandlerBase::IsChunkedModule() const noexcept
{
    return m_bChunkedModule;
}

inline runtime::CHttpHandlerBase::EN_HANDLER_STATE runtime::CHttpHandlerBase::GetState() const noexcept
{
    return m_State;
}

inline char* runtime::CHttpHandlerBase::GetBuffer() const noexcept
{
    return m_pBuffer;
}

inline std::size_t runtime::CHttpHandlerBase::GetBufferLength() const noexcept
{
    return m_nBytes;
}

inline char* runtime::CHttpHandlerBase::GetSendBuffer() noexcept
{
    return m_pSendBuffer;
}

inline std::size_t runtime::CHttpHandlerBase::GetSendBufferSize() const noexcept
{
    return m_nSendBufSize;
}

inline bool runtime::CHttpHandlerBase::isSpace(const char c) noexcept
{
    return c == ' ' || c == '\t';
}

inline bool runtime::CHttpHandlerBase::IsEndOfLine(const char* const psz) noexcept
{
    return ('\r' == *psz && '\n' == *(psz + 1));
}

inline char* runtime::CHttpHandlerBase::SkipSpaces(char* p) noexcept
{
    while (runtime::isSpace(*p))
        ++p;
    return p;
}

inline bool runtime::CHttpHandlerBase::IsBufferEnd(const char* const pCurBuf) noexcept
{
    return !(*pCurBuf);
}
