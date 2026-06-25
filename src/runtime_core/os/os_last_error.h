// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstring>
#include <iterator>
#include <string>

#include <fmt/format.h>

#include "runtime_core/comm_def.h"

#include "runtime_core/log.h"

#ifdef DISABLE_LOGGING
#define RUNTIME_CORE_SYS_ERROR_LOG(...) ((void)0)
#define RUNTIME_CORE_SYS_INFO_LOG(...) ((void)0)
#else
namespace runtime::socket
{
    constexpr std::int32_t RUNTIME_CORE_DEF_MAX_ERROR_STRING_LENGTH = 256;

    // Sets the thread-local errno value.
    inline void setLastError(std::int32_t error) noexcept;

    // Returns the current thread-local errno value.
    [[nodiscard]] inline std::int32_t getLastError() noexcept;

    // Formats an errno value into the supplied buffer.
    inline void formatErrorString(std::int32_t errnum, char* buf, std::uint32_t buflen) noexcept;

    template <typename... Args>
    void logLastError(const runtime::SLogParam& logParam, const char* formatString, Args&&... args) noexcept;
} // namespace runtime::socket

#define RUNTIME_CORE_SYS_WITH_LEVEL_LOG(LOG_LEVEL, FORMAT_STRING, ...)                                                                                            \
    do                                                                                                                                                   \
    {                                                                                                                                                    \
        if (runtime::isWriteLog(runtime::kRunLogType, LOG_LEVEL))                                                                                            \
        {                                                                                                                                                \
            runtime::socket::logLastError(runtime::SLogParam{runtime::kRunLogType, LOG_LEVEL, __LINE__, 0, sizeof(__FILE__) - 1, __FILE__}, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__); \
        }                                                                                                                                                \
    } while (0)

#define RUNTIME_CORE_SYS_ERROR_LOG(FORMAT_STRING, ...) RUNTIME_CORE_SYS_WITH_LEVEL_LOG(runtime::kLevelError, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)
#define RUNTIME_CORE_SYS_WARNING_LOG(FORMAT_STRING, ...) RUNTIME_CORE_SYS_WITH_LEVEL_LOG(runtime::kLevelWarning, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)
#define RUNTIME_CORE_SYS_INFO_LOG(FORMAT_STRING, ...) RUNTIME_CORE_SYS_WITH_LEVEL_LOG(runtime::kLevelInfo, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)
#include "runtime_core/os/os_last_error.inl"
#endif
