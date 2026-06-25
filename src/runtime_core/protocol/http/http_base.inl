// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

inline runtime::RuntimeString& runtime::CHttpBase::GetKeyValue() noexcept
{
    return m_sKeyValue;
}

template <typename NUMBER_TYPE>
void runtime::CHttpBase::PushKeyValue(const char* pszKey, const std::size_t nKey, const NUMBER_TYPE nValue) noexcept
{
    m_sKeyValue.Append(pszKey, nKey);
    m_sKeyValue.Append(RUNTIME_CORE_STR_PARAM(": "));
    m_sKeyValue += nValue;
    m_sKeyValue.Append(RUNTIME_CORE_STR_PARAM("\r\n"));
}

inline runtime::HttpBlob& runtime::CHttpBase::GetBodyRef() noexcept
{
    return m_Body;
}

inline void runtime::CHttpBase::SetChunked(const bool bChunked) noexcept
{
    m_bChunked = bChunked;
}

inline bool runtime::CHttpBase::IsChunked() const noexcept
{
    return m_bChunked;
}