// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

inline void runtime::CServerHttpHandler::SetSseActive(const bool bActive) noexcept
{
    m_bSseActive = bActive;
}

inline bool runtime::CServerHttpHandler::IsSseActive() const noexcept
{
    return m_bSseActive;
}

inline bool runtime::CServerHttpHandler::HasPendingSseEvents() const noexcept
{
    return !m_sseEventQueue.empty();
}

inline std::uint16_t runtime::CServerHttpHandler::GetPortNo() const noexcept
{
    return m_nPortNo;
}

inline void runtime::CServerHttpHandler::SetPortNo(const std::uint16_t nPortNo) noexcept
{
    m_nPortNo = nPortNo;
}

inline bool runtime::CServerHttpHandler::IsServiceProcessed() const noexcept
{
    return m_bServiceprocessed;
}

inline void runtime::CServerHttpHandler::SetServiceProcessed() noexcept
{
    m_bServiceprocessed = true;
}

inline bool runtime::CServerHttpHandler::IsHadSetKeepAliveAttribute() const noexcept
{
    return m_bHadSetKeepAliveAttribute;
}

inline void runtime::CServerHttpHandler::SetKeepAliveAttributeFlag() noexcept
{
    m_bHadSetKeepAliveAttribute = true;
}

inline bool runtime::CServerHttpHandler::IsKeepAliveIdle() const noexcept
{
    return m_bKeepAliveIdle;
}

inline void runtime::CServerHttpHandler::SetKeepAliveIdle(const bool bKeepAliveIdle) noexcept
{
    m_bKeepAliveIdle = bKeepAliveIdle;
}

inline runtime::IServerUrlProc* runtime::CServerHttpHandler::GetUrlProc() const noexcept
{
    return m_pUrlProc;
}

inline runtime::RuntimeString& runtime::CServerHttpHandler::GetCharset() noexcept
{
    return m_strCharSet;
}

inline const runtime::RuntimeString& runtime::CServerHttpHandler::GetCharset() const noexcept
{
    return m_strCharSet;
}

inline runtime::RuntimeString& runtime::CServerHttpHandler::GetContentType() noexcept
{
    return m_strContentType;
}

inline const runtime::RuntimeString& runtime::CServerHttpHandler::GetContentType() const noexcept
{
    return m_strContentType;
}

inline void runtime::CServerHttpHandler::SetSessionID(const std::uint32_t nSessionID) noexcept
{
    m_nSessionID = nSessionID;
}

inline std::uint32_t runtime::CServerHttpHandler::GetSessionID() const noexcept
{
    return m_nSessionID;
}
