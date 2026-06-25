// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

inline std::uint32_t runtime::CNestServerHttpService::GetTimeoutValue() const noexcept
{
    return m_nTimeoutValue;
}

inline void runtime::CNestServerHttpService::SetTimeoutValue(const std::uint32_t nTimeoutValue) noexcept
{
    if (nTimeoutValue)
    {
        m_nTimeoutValue = nTimeoutValue;
    }
}