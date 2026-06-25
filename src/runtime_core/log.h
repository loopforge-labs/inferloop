// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstring>
#include <exception>
#include <iterator>
#include <string>

#include <fmt/format.h>

#include "runtime_core/comm_def.h"

#include "runtime_core/export.h"

#ifdef DISABLE_LOGGING
#define RUNTIME_CORE_RUN_ERROR_LOG(...) ((void)0)
#define RUNTIME_CORE_RUN_WARNING_LOG(...) ((void)0)
#define RUNTIME_CORE_RUN_INFO_LOG(...) ((void)0)
#define RUNTIME_CORE_RUN_FINE_LOG(...) ((void)0)
#define RUNTIME_CORE_IFACE_ERROR_LOG(...) ((void)0)
#define RUNTIME_CORE_IFACE_WARNING_LOG(...) ((void)0)
#define RUNTIME_CORE_IFACE_INFO_LOG(...) ((void)0)
#define RUNTIME_CORE_IFACE_FINE_LOG(...) ((void)0)
#define RUNTIME_CORE_STC_ERROR_LOG(...) ((void)0)
#define RUNTIME_CORE_STC_WARNING_LOG(...) ((void)0)
#define RUNTIME_CORE_STC_INFO_LOG(...) ((void)0)
#define RUNTIME_CORE_STC_FINE_LOG(...) ((void)0)
#define RUNTIME_CORE_ERROR_BIN_LOG(...) ((void)0)
#define RUNTIME_CORE_WARNING_BIN_LOG(...) ((void)0)
#define RUNTIME_CORE_INFO_BIN_LOG(...) ((void)0)
#define RUNTIME_CORE_FINE_BIN_LOG(...) ((void)0)
#define RUNTIME_CORE_RUN_DEBUG_LOG(...) ((void)0)
#else
namespace runtime
{
    enum LOG_TYPE
    {
        kMinLogType = 0,
        kUnknownLogType = 0,
        kRunLogType = 1,
        kInterfaceLogType = 2,
        kStatisticLogType = 3,
        kMaxLogType = 4,
    };

    enum LOG_MSG_TYPE
    {
        kLogMsgAscii = 0,
        kLogMsgHex = 1
    };

    enum LOG_LEVEL
    {
        kLevelOff = 0,
        kLevelError = 1,
        kLevelWarning = 2,
        kLevelInfo = 3,
        kLevelFine = 4
    };

    struct SLogParam
    {
        const std::uint32_t m_logType;
        const std::uint32_t m_logLevel;
        const std::uint32_t m_fileLine;
        const std::uint32_t m_logSup; // log suppressor
        const std::size_t m_fileNameLen;
        const char* m_pszFileName;
    };

    struct SLogInfo
    {
        const char* m_pszWriteLogFileName;
        const std::size_t m_writeLogFileNameLen;
        const char* m_pszLog;
        const std::size_t m_logLen;
        const std::uint32_t m_writeFileLine;
        const std::uint32_t m_logSup; // log suppressor
    };
    RUNTIME_CORE_EXPORT void Log(std::uint32_t logType, const SLogInfo& logInfo) noexcept;
    RUNTIME_CORE_EXPORT bool isWriteLog(std::uint32_t logType, std::uint32_t logLevel) noexcept;
    RUNTIME_CORE_EXPORT bool isWriteRunLogFine() noexcept;
    RUNTIME_CORE_EXPORT bool isWriteRunLogInfo() noexcept;
    RUNTIME_CORE_EXPORT bool isWriteRunLogWarning() noexcept;
    RUNTIME_CORE_EXPORT bool isWriteRunLogError() noexcept;
    // Management-only API: not concurrency-safe with the hot logging path.
    // Intended for startup or controlled maintenance windows where delayed
    // visibility is acceptable; do not call concurrently with high-rate logging.
    RUNTIME_CORE_EXPORT void ChangeLogLevel(const std::uint32_t logLevel, const std::uint32_t logType) noexcept;

    RUNTIME_CORE_EXPORT void MarkLogInitialized() noexcept;
    RUNTIME_CORE_EXPORT void MarkLogUninitialized() noexcept;
    RUNTIME_CORE_EXPORT bool isLogInitialized() noexcept;

    template <typename... Args>
    void LogImpl(const runtime::SLogParam& logParam, const char* format, Args&&... args) noexcept;

    RUNTIME_CORE_EXPORT void AddLogInfo(std::string& log, const SLogParam& param) noexcept;
} // namespace runtime

#define RUNTIME_CORE_LOG_IMPL(LOG_TYPE, LOG_LEVEL, IS_LOG_SUP, FORMAT_STRING, ...)                                                                        \
    do                                                                                                                                           \
    {                                                                                                                                            \
        if (runtime::isWriteLog(LOG_TYPE, LOG_LEVEL))                                                                                                \
        {                                                                                                                                        \
            runtime::LogImpl(runtime::SLogParam{LOG_TYPE, LOG_LEVEL, __LINE__, IS_LOG_SUP, sizeof(__FILE__) - 1, __FILE__}, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__); \
        }                                                                                                                                        \
    } while (0)

#define RUNTIME_CORE_RUN_ERROR_LOG(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kRunLogType, runtime::kLevelError, 0, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)

#define RUNTIME_CORE_RUN_WARNING_LOG(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kRunLogType, runtime::kLevelWarning, 0, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)

#define RUNTIME_CORE_RUN_INFO_LOG(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kRunLogType, runtime::kLevelInfo, 0, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)

#define RUNTIME_CORE_RUN_FINE_LOG(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kRunLogType, runtime::kLevelFine, 0, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)

#if !defined(NDEBUG)
    #define RUNTIME_CORE_RUN_DEBUG_LOG(FORMAT_STRING, ...) \
        RUNTIME_CORE_LOG_IMPL(runtime::kRunLogType, runtime::kLevelInfo, 0, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)        
    #define RUNTIME_CORE_RUN_DEBUG_LOG_SUP(FORMAT_STRING, ...) \
        RUNTIME_CORE_LOG_IMPL(runtime::kRunLogType, runtime::kLevelInfo, 1, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)
#else
    #define RUNTIME_CORE_RUN_DEBUG_LOG(FORMAT_STRING, ...) ((void)0)
    #define RUNTIME_CORE_RUN_DEBUG_LOG_SUP(FORMAT_STRING, ...) ((void)0)
#endif

// Logging macros WITHOUT suppression functionality
#define RUNTIME_CORE_IFACE_ERROR_LOG(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kInterfaceLogType, runtime::kLevelError, 0, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)
#define RUNTIME_CORE_IFACE_WARNING_LOG(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kInterfaceLogType, runtime::kLevelWarning, 0, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)
#define RUNTIME_CORE_IFACE_INFO_LOG(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kInterfaceLogType, runtime::kLevelInfo, 0, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)
#define RUNTIME_CORE_IFACE_FINE_LOG(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kInterfaceLogType, runtime::kLevelFine, 0, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)

#define RUNTIME_CORE_STC_ERROR_LOG(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kStatisticLogType, runtime::kLevelError, 0, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)
#define RUNTIME_CORE_STC_WARNING_LOG(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kStatisticLogType, runtime::kLevelWarning, 0, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)
#define RUNTIME_CORE_STC_INFO_LOG(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kStatisticLogType, runtime::kLevelInfo, 0, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)
#define RUNTIME_CORE_STC_FINE_LOG(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kStatisticLogType, runtime::kLevelFine, 0, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)

// Logging macros WITH suppression functionality enabled
#define RUNTIME_CORE_RUN_ERROR_LOG_SUP(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kRunLogType, runtime::kLevelError, 1, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)

#define RUNTIME_CORE_RUN_WARNING_LOG_SUP(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kRunLogType, runtime::kLevelWarning, 1, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)

#define RUNTIME_CORE_RUN_INFO_LOG_SUP(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kRunLogType, runtime::kLevelInfo, 1, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)

#define RUNTIME_CORE_RUN_FINE_LOG_SUP(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kRunLogType, runtime::kLevelFine, 1, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)

#define RUNTIME_CORE_IFACE_ERROR_LOG_SUP(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kInterfaceLogType, runtime::kLevelError, 1, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)
#define RUNTIME_CORE_IFACE_WARNING_LOG_SUP(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kInterfaceLogType, runtime::kLevelWarning, 1, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)
#define RUNTIME_CORE_IFACE_INFO_LOG_SUP(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kInterfaceLogType, runtime::kLevelInfo, 1, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)
#define RUNTIME_CORE_IFACE_FINE_LOG_SUP(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kInterfaceLogType, runtime::kLevelFine, 1, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)

#define RUNTIME_CORE_STC_ERROR_LOG_SUP(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kStatisticLogType, runtime::kLevelError, 1, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)
#define RUNTIME_CORE_STC_WARNING_LOG_SUP(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kStatisticLogType, runtime::kLevelWarning, 1, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)
#define RUNTIME_CORE_STC_INFO_LOG_SUP(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kStatisticLogType, runtime::kLevelInfo, 1, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)
#define RUNTIME_CORE_STC_FINE_LOG_SUP(FORMAT_STRING, ...) \
    RUNTIME_CORE_LOG_IMPL(runtime::kStatisticLogType, runtime::kLevelFine, 1, FORMAT_STRING __VA_OPT__(, ) __VA_ARGS__)

#include "runtime_core/log.inl"
#endif
