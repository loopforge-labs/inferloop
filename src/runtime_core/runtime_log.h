// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <filesystem>
#include <list>
#include <map>
#include <string>
#include <vector>

#include "runtime_core/comm_def.h"

#include "runtime_core/export.h"

#include "runtime_core/log.h"
#include "runtime_core/timer/task_timer_handler.h"
#include "runtime_core/message_encoding/serialization_codec.h"
#include "runtime_core/reactor/service_reactor.h"

#if defined(_LINUX_PLATFORM_) || defined(_ANDROID_PLATFORM_) || defined(_ARM_LINUX_PLATFORM_)
#else
#error "Only Linux/Android ARM reactor implementations are retained in this trimmed tree."
#endif

namespace runtime
{
    class RuntimeLogTestAccessor;
    class RUNTIME_CORE_EXPORT RuntimeLog final : public ServiceReactor
    {
        static constexpr std::uint32_t K_LOG_FILE_SWITCH_TIMER_INTERVAL = 60;
        static constexpr std::uint32_t K_WAIT_LOG_THREAD_STARTUP_TIME = 30;
        static constexpr std::uint32_t K_LOG_SUPPRESSION_DURATION_SEC = 6;

    public:
        struct LogParameter
        {
            std::uint32_t m_logType = 0;
            std::size_t m_maxLogFileSize = 0;
            std::int32_t m_maxLogBackupNumber = 0;
            std::int32_t m_logLevel = 0;
            RuntimeString m_logTypeName;
            RuntimeString m_logFileName;
            RuntimeString m_logFilePath;
        };

        class LogMessage
        {
        public:
            static constexpr std::uint16_t MSG_TYPE = kWriteLogType;

            void getSerializedSize(std::size_t& size) noexcept
            {
                runtime::getSerializedSize(size, m_log);
                runtime::getSerializedSize(size, m_writeFileName);
                runtime::getSerializedSize(size, m_writeFileLine);
                runtime::getSerializedSize(size, m_logType);
                runtime::getSerializedSize(size, m_logSup);
            }

            template <typename ENCODER_TYPE>
            void encodeValue(char*& buf) noexcept
            {
                runtime::encodeValue<ENCODER_TYPE>(buf, m_log);
                runtime::encodeValue<ENCODER_TYPE>(buf, m_writeFileName);
                runtime::encodeValue<ENCODER_TYPE>(buf, m_writeFileLine);
                runtime::encodeValue<ENCODER_TYPE>(buf, m_logType);
                runtime::encodeValue<ENCODER_TYPE>(buf, m_logSup);
            }

            template <typename DECODER_TYPE>
            std::int32_t decodeValue(runtime::DecodeContext& cxt) noexcept
            {
                if (runtime::decodeValue<DECODER_TYPE>(m_log, cxt)) { return -1; }
                if (runtime::decodeValue<DECODER_TYPE>(m_writeFileName, cxt)) { return -1; }
                if (runtime::decodeValue<DECODER_TYPE>(m_writeFileLine, cxt)) { return -1; }
                if (runtime::decodeValue<DECODER_TYPE>(m_logType, cxt)) { return -1; }
                return runtime::decodeValue<DECODER_TYPE>(m_logSup, cxt) ? -1 : 0;
            }

            template <typename DECODER_TYPE>
            std::int32_t destroyValue(runtime::DecodeContext& cxt) noexcept
            {
                if (runtime::destroyValue<DECODER_TYPE>(m_log, cxt)) { return -1; }
                if (runtime::destroyValue<DECODER_TYPE>(m_writeFileName, cxt)) { return -1; }
                if (runtime::destroyValue<DECODER_TYPE>(m_writeFileLine, cxt)) { return -1; }
                if (runtime::destroyValue<DECODER_TYPE>(m_logType, cxt)) { return -1; }
                return runtime::destroyValue<DECODER_TYPE>(m_logSup, cxt) ? -1 : 0;
            }

            RuntimeStringView m_log;
            RuntimeStringView m_writeFileName;
            std::uint32_t m_writeFileLine;
            std::uint32_t m_logType;
            std::uint32_t m_logSup; // log suppressor
        };

    private:
        class LogFileState
        {
        public:
            LogFileState() noexcept;
            ~LogFileState() noexcept;
            void Clear() noexcept;

            std::uint32_t m_logType;
            std::uint32_t m_logLevel;
            std::uint32_t m_maxLogFileSize;
            std::int32_t m_maxLogBackupNumber;
            std::uint32_t m_lastBackupHour;
            std::size_t m_curFileSize;
            time_t m_lastBackupTime;
            runtime::socket::handle_type m_hCurLogFile;
            std::list<std::string> m_backFileNameList;
            std::string m_logTypeName;
            std::string m_logFileName;
            std::string m_logFilePath;
            std::string m_fullLogFileName;
        };

    public:
        RuntimeLog() noexcept;
        ~RuntimeLog() noexcept override;

        RES_TYPE Exit(EXIT_TASK_PARAM param) noexcept override;
        std::int32_t InitLog(const std::list<LogParameter>& rLogParameterList) noexcept;

        void Log(std::uint32_t logType, LogMessage& logMsg) noexcept;

        void AddLogInfo(std::string& log, const SLogParam& param) const noexcept;

        std::uint32_t GetnLogLevel(std::uint32_t logType = kRunLogType) const noexcept;
        bool isWriteLog(std::uint32_t logType, std::uint32_t logLevel) const noexcept;
        bool isWriteRunLogFine() const noexcept;
        bool isWriteRunLogInfo() const noexcept;
        bool isWriteRunLogWarning() const noexcept;
        bool isWriteRunLogError() const noexcept;

        void OnTimeout(TaskTimerHandler<RuntimeLog>* serviceTimerHandlerUpCaller) noexcept;

        static RuntimeLog& Instance() noexcept;

        void processMessage(typename ServiceReactor::MessagePtr msg) noexcept;
        // Management-only API: intentionally avoids atomics/locking to keep the
        // log write fast path lean. Callers must not race this with concurrent
        // high-rate logging; delayed effect is acceptable by contract.
        void ChangeLogLevel(const std::uint32_t logLevel, const std::uint32_t logType) noexcept;

    protected:
        std::int32_t OnInit() noexcept override;
        std::int32_t OnExit() noexcept override;

        ServiceReactor::ChannelHandler* AllocateChannelServiceHandler() noexcept override;

    private:
        friend class RuntimeLogTestAccessor;

        class LogSuppressorKey
        {
        public:
            LogSuppressorKey(const RuntimeString& fileName, std::uint32_t line) noexcept;
            [[nodiscard]] bool operator<(const LogSuppressorKey& other) const noexcept;

        private:
            std::string m_fileName;
            std::uint32_t m_line;
        };

        class LogSuppressorTimer;

        using LogSuppressorMap = std::map<LogSuppressorKey, LogSuppressorTimer*>;
        using LogSuppressorMapIter = typename LogSuppressorMap::iterator;

        class LogSuppressorTimer final : public TimerHandler
        {
        public:
            LogSuppressorTimer(RuntimeLog& logImpl);

        public:
            void UpdateIterator(const LogSuppressorMapIter it) noexcept;
            void OnTimer() noexcept override;
            LogSuppressorMapIter getIterator() noexcept;

        private:
            RuntimeLog& m_logImpl;
            LogSuppressorMapIter m_it;
        };

        void OnTimeout(LogSuppressorTimer* logSuppressorTimer) noexcept;
        void WriteLogToMQ(runtime::Message* message) noexcept;
        runtime::socket::s_size_t WriteLogToFile(LogFileState& logInfo, const char* log, std::size_t logLen) noexcept;
        std::int32_t BackupFile(LogFileState& logInfo) noexcept;
        std::int32_t ArchiveFile(LogFileState& rLogInfo) noexcept;
        static void getBackFileName(LogFileState& rLogInfo, time_t now, RuntimeString& backupFileName) noexcept;

        static std::int32_t ResetAndReopenLogFile(LogFileState& rLogInfo) noexcept;
        void HandleSwitchLogFile() noexcept;
        void Clear() noexcept;
        static runtime::socket::handle_type OpenLogFile(const RuntimeString& logFileName) noexcept;
        static std::string ExtractLogFileName(const LogFileState& logInfo);
        static std::string BuildBackupPrefix(const LogFileState& logInfo);
        static bool isBackupCandidateForLog(const std::filesystem::directory_entry& entry,
                                            const LogFileState& logInfo);

        std::size_t getBackupFileCountForTest(std::uint32_t logType) const noexcept;
        bool ContainsBackupFileForTest(std::uint32_t logType, const char* filePath) const noexcept;
        bool isLogTypeInitializedForTest(std::uint32_t logType) const noexcept;

        std::int32_t m_switchLength;
        std::int32_t m_switchLogArchive;
        std::uint32_t m_timerInterval;
        std::uint32_t m_logSuppressionDurationSec;
        time_t m_startTime;
        time_t m_nextBackupTime;
        std::string m_LogArchivePath;
        TaskTimerHandler<RuntimeLog> m_serviceTimerHandlerUpCaller;
        LogFileState m_aryLogInfo[kMaxLogType];

        LogSuppressorMap* m_logSuppressorMap;
    };

    class RuntimeLogTestAccessor
    {
    public:
        static std::size_t getBackupFileCount(const RuntimeLog& logImpl, std::uint32_t logType) noexcept;
        static bool ContainsBackupFile(const RuntimeLog& logImpl, std::uint32_t logType, const char* path) noexcept;
        static bool isLogTypeInitialized(const RuntimeLog& logImpl, std::uint32_t logType) noexcept;
        static std::string getFullLogFileName(const RuntimeLog& logImpl, std::uint32_t logType);
        static std::vector<std::string> getBackupFiles(const RuntimeLog& logImpl, std::uint32_t logType);
    };

} // namespace runtime
#include "runtime_core/runtime_log.inl"
