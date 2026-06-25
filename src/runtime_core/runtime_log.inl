// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/project_assert.h"

inline bool runtime::RuntimeLog::isWriteRunLogFine() const noexcept
{
#if !defined(NDEBUG)

    if (m_aryLogInfo[kRunLogType].m_logType == kRunLogType)
    {
        return kLevelFine <= m_aryLogInfo[kRunLogType].m_logLevel;
    }
    RUNTIME_CORE_ASSERT(false);

    return false;
#else
    return runtime::kLevelFine <= m_aryLogInfo[runtime::kRunLogType].m_logLevel;
#endif
}

inline bool runtime::RuntimeLog::isWriteRunLogInfo() const noexcept
{
#if !defined(NDEBUG)

    if (m_aryLogInfo[kRunLogType].m_logType == kRunLogType)
    {
        return kLevelInfo <= m_aryLogInfo[kRunLogType].m_logLevel;
    }
    RUNTIME_CORE_ASSERT(false);

    return false;
#else
    return runtime::kLevelInfo <= m_aryLogInfo[runtime::kRunLogType].m_logLevel;
#endif
}

inline bool runtime::RuntimeLog::isWriteRunLogWarning() const noexcept
{
#if !defined(NDEBUG)

    if (m_aryLogInfo[kRunLogType].m_logType == kRunLogType)
    {
        return kLevelWarning <= m_aryLogInfo[kRunLogType].m_logLevel;
    }
    RUNTIME_CORE_ASSERT(false);

    return false;
#else
    return runtime::kLevelWarning <= m_aryLogInfo[runtime::kRunLogType].m_logLevel;
#endif
}

inline bool runtime::RuntimeLog::isWriteRunLogError() const noexcept
{
#if !defined(NDEBUG)

    if (m_aryLogInfo[kRunLogType].m_logType == kRunLogType)
    {
        return kLevelError <= m_aryLogInfo[kRunLogType].m_logLevel;
    }
    RUNTIME_CORE_ASSERT(false);

    return false;
#else
    return runtime::kLevelError <= m_aryLogInfo[runtime::kRunLogType].m_logLevel;
#endif
}

inline void runtime::RuntimeLog::LogSuppressorTimer::UpdateIterator(const LogSuppressorMapIter it) noexcept
{
    m_it = it;
}

inline void runtime::RuntimeLog::LogSuppressorTimer::OnTimer() noexcept
{
    m_logImpl.OnTimeout(this);
}

inline runtime::RuntimeLog::LogSuppressorMapIter runtime::RuntimeLog::LogSuppressorTimer::getIterator() noexcept
{
    return m_it;
}