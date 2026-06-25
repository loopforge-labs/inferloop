// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

inline void runtime::socket::setLastError(const std::int32_t error) noexcept
{
    errno = error;
}

inline std::int32_t runtime::socket::getLastError() noexcept
{
    return errno;
}

inline void runtime::socket::formatErrorString(std::int32_t errnum, char* buf, std::uint32_t buflen) noexcept
{
    if (buf == nullptr || buflen == 0)
    {
        return;
    }

    *buf = '\0';

#if defined(__GLIBC__)
    char* msg = ::strerror_r(errnum, buf, buflen);
    if (msg != nullptr && msg != buf)
    {
        const std::size_t msgLen = std::strlen(msg);
        const std::size_t copyLen = (msgLen < buflen - 1) ? msgLen : buflen - 1;
        std::memcpy(buf, msg, copyLen);
        buf[copyLen] = '\0';
    }
    else if (msg == nullptr)
    {
        const char* fallback = "Unknown error";
        const std::size_t fallbackLen = std::strlen(fallback);
        const std::size_t copyLen = (fallbackLen < buflen - 1) ? fallbackLen : buflen - 1;
        std::memcpy(buf, fallback, copyLen);
        buf[copyLen] = '\0';
    }
#else
    const int ret = ::strerror_r(errnum, buf, buflen);
    if (ret != 0)
    {
        char* p = buf;
        const char* prefix = "Unknown error ";
        const std::size_t prefixLen = std::strlen(prefix);
        const std::size_t maxCopy = buflen - 1;

        const std::size_t prefixCopy = (maxCopy < prefixLen) ? maxCopy : prefixLen;
        std::memcpy(p, prefix, prefixCopy);
        p += prefixCopy;

        if (maxCopy > prefixCopy)
        {
            auto [ptr, ec] = std::to_chars(p, buf + buflen - 1, errnum);
            p = (ec == std::errc{}) ? ptr : p;
        }

        *p = '\0';
    }
#endif
}

template <typename... Args>
void runtime::socket::logLastError(const runtime::SLogParam& logParam, const char* formatString, Args&&... args) noexcept
{
    const std::int32_t lastError = runtime::socket::getLastError();
    char arrErrorBuf[runtime::socket::RUNTIME_CORE_DEF_MAX_ERROR_STRING_LENGTH];

    runtime::socket::formatErrorString(lastError, arrErrorBuf, runtime::socket::RUNTIME_CORE_DEF_MAX_ERROR_STRING_LENGTH);

    std::string log;
    log.reserve(512);

    runtime::AddLogInfo(log, logParam);

    fmt::vformat_to(std::back_inserter(log), formatString, fmt::make_format_args(args...));
    fmt::vformat_to(std::back_inserter(log), " Last error code: {}, reason: {}.\n",
                    fmt::make_format_args(lastError, arrErrorBuf));

    runtime::SLogInfo logInfo = {
        logParam.m_pszFileName,
        logParam.m_fileNameLen,
        log.c_str(),
        log.size(),
        logParam.m_fileLine,
        logParam.m_logSup};
    Log(logParam.m_logType, logInfo);
}
