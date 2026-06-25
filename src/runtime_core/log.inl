// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

namespace runtime
{
template <typename... Args>
inline void LogImpl(const runtime::SLogParam& logParam, const char* format, Args&&... args) noexcept
{
    try
    {
        std::string log;
        log.reserve(256);
        runtime::AddLogInfo(log, logParam);
        fmt::vformat_to(std::back_inserter(log), format, fmt::make_format_args(args...));
        if (log.empty() || log.back() != '\n')
        {
            log.push_back('\n');
        }

        const SLogInfo logInfo{
            logParam.m_pszFileName,
            logParam.m_fileNameLen,
            log.c_str(),
            log.size(),
            logParam.m_fileLine,
            logParam.m_logSup};
        Log(logParam.m_logType, logInfo);
    }
    catch (const std::exception&)
    {
        const SLogInfo fallbackInfo{
            logParam.m_pszFileName,
            logParam.m_fileNameLen,
            format != nullptr ? format : "",
            format != nullptr ? std::strlen(format) : 0U,
            logParam.m_fileLine,
            logParam.m_logSup};
        Log(logParam.m_logType, fallbackInfo);
    }
}
} // namespace runtime
