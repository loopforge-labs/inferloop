// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"
#include "runtime_core/runtime_log.h"

namespace
{
    std::atomic<bool> g_logReady{false};
}

void runtime::Log(const std::uint32_t logType, const SLogInfo& logInfo) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(!g_logReady.load(std::memory_order_acquire)))
    {
        if (logInfo.m_pszLog && logInfo.m_logLen > 0U)
        {
            (void)std::fwrite(logInfo.m_pszLog, 1U, logInfo.m_logLen, stdout);
            if (logInfo.m_pszLog[logInfo.m_logLen - 1] != '\n')
            {
                (void)std::fputc('\n', stdout);
            }
            (void)std::fflush(stdout);
        }
        return;
    }

    RuntimeLog::LogMessage logMsg;
    logMsg.m_log.Assign(logInfo.m_pszLog, logInfo.m_logLen);
    logMsg.m_writeFileName.Assign(logInfo.m_pszWriteLogFileName, logInfo.m_writeLogFileNameLen);
    logMsg.m_writeFileLine = logInfo.m_writeFileLine;
    logMsg.m_logSup = logInfo.m_logSup;
    RuntimeLog::Instance().Log(logType, logMsg);
}

bool runtime::isWriteLog(const std::uint32_t logType, const std::uint32_t logLevel) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(!g_logReady.load(std::memory_order_acquire)))
    {
        return true; // Always log during fallback mode
    }
    return RuntimeLog::Instance().isWriteLog(logType, logLevel);
}

bool runtime::isWriteRunLogFine() noexcept
{
    if (RUNTIME_CORE_UNLIKELY(!g_logReady.load(std::memory_order_acquire)))
    {
        return true;
    }
    return RuntimeLog::Instance().isWriteRunLogFine();
}

bool runtime::isWriteRunLogInfo() noexcept
{
    if (RUNTIME_CORE_UNLIKELY(!g_logReady.load(std::memory_order_acquire)))
    {
        return true;
    }
    return RuntimeLog::Instance().isWriteRunLogInfo();
}

bool runtime::isWriteRunLogWarning() noexcept
{
    if (RUNTIME_CORE_UNLIKELY(!g_logReady.load(std::memory_order_acquire)))
    {
        return true;
    }
    return RuntimeLog::Instance().isWriteRunLogWarning();
}

bool runtime::isWriteRunLogError() noexcept
{
    if (RUNTIME_CORE_UNLIKELY(!g_logReady.load(std::memory_order_acquire)))
    {
        return true;
    }
    return RuntimeLog::Instance().isWriteRunLogError();
}

void runtime::ChangeLogLevel(const std::uint32_t logLevel, const std::uint32_t logType) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(!g_logReady.load(std::memory_order_acquire)))
    {
        return;
    }
    RuntimeLog::Instance().ChangeLogLevel(logLevel, logType);
}

void runtime::AddLogInfo(std::string& log, const SLogParam& param) noexcept
{
    RuntimeLog::Instance().AddLogInfo(log, param);
}

void runtime::MarkLogInitialized() noexcept
{
    g_logReady.store(true, std::memory_order_release);
}

void runtime::MarkLogUninitialized() noexcept
{
    g_logReady.store(false, std::memory_order_release);
}

bool runtime::isLogInitialized() noexcept
{
    return g_logReady.load(std::memory_order_acquire);
}