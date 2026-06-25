// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <thread>

#include "runtime_core/project_macros.h"

#include "runtime_core/project_assert.h"
#include "runtime_core/allocator.h"
#include "runtime_core/log.h"

#include "runtime_core/os/os_last_error.h"
#include "runtime_core/os/os_file.h"
#include "runtime_core/os/os_time.h"
#include "runtime_core/configure/configure.h"
#include "runtime_core/get_time.h"
#include "runtime_core/runtime_log.h"

#define RUNTIME_CORE_RUN_LOG_NAME "run"
#define RUNTIME_CORE_INTERFACE_LOG_NAME "interface"
#define RUNTIME_CORE_STC_LOG_NAME "statistic"
#define RUNTIME_CORE_LOG_ARCHIVE_PATH "log_archive"

namespace
{
    bool EnsureDirectoryExists(const char* path) noexcept
    {
        if (path == nullptr || *path == '\0')
        {
            return false;
        }

        const std::filesystem::path directoryPath(path);
        std::error_code ec;
        if (std::filesystem::is_directory(directoryPath, ec))
        {
            return true;
        }

        if (ec)
        {
            return false;
        }

        std::filesystem::create_directories(directoryPath, ec);
        return !ec && std::filesystem::is_directory(directoryPath, ec);
    }

    // Log file backup and archive configuration constants
    constexpr int MAX_BACKUP_FILENAME_ATTEMPTS = 100; // Maximum attempts to generate unique backup filename
    constexpr int MAX_FILE_COPY_RETRIES = 3;          // Maximum retries for file copy operations
    constexpr int BASE_RETRY_DELAY_MS = 100;          // Base delay in milliseconds for exponential backoff
    constexpr int DEFAULT_ROTATION_PERIOD_DAYS = 1;   // Default log rotation period in days
} // namespace

runtime::RuntimeLog::LogFileState::LogFileState() noexcept
    : m_logType(0)
    , m_logLevel(kLevelError)
    , m_maxLogFileSize(0)
    , m_maxLogBackupNumber(0)
    , m_lastBackupHour(24)
    , m_curFileSize(0)
    , m_lastBackupTime(0xFFFFFFFF)
    , m_hCurLogFile(RUNTIME_CORE_INVALID_HANDLE)
{
}

runtime::RuntimeLog::LogFileState::~LogFileState() noexcept
{
    Clear();
}

void runtime::RuntimeLog::LogFileState::Clear() noexcept
{
    if (RUNTIME_CORE_INVALID_HANDLE != m_hCurLogFile)
    {
        runtime::socket::Close(m_hCurLogFile);
        m_hCurLogFile = RUNTIME_CORE_INVALID_HANDLE;
    }

    m_logType = 0;
    m_logLevel = kLevelError;
    m_maxLogFileSize = 0;
    m_maxLogBackupNumber = 0;
    m_lastBackupHour = 0;
    m_curFileSize = 0;
    m_lastBackupTime = 0;
    m_backFileNameList.clear();
    m_logTypeName.clear();
    m_logFileName.clear();
    m_logFilePath.clear();
    m_fullLogFileName.clear();
}

std::string runtime::RuntimeLog::ExtractLogFileName(const LogFileState& logInfo)
{
    return std::filesystem::path(logInfo.m_fullLogFileName).filename().string();
}

std::string runtime::RuntimeLog::BuildBackupPrefix(const LogFileState& logInfo)
{
    std::string prefix = logInfo.m_logFileName;
    if (!prefix.empty())
    {
        const std::string_view suffix = ".log";
        if (prefix.size() > suffix.size() &&
            prefix.compare(prefix.size() - suffix.size(), suffix.size(), suffix) == 0)
        {
            prefix.erase(prefix.size() - suffix.size());
        }
    }

    if (prefix.empty())
    {
        prefix = std::filesystem::path(logInfo.m_fullLogFileName).stem().string();
    }

    return prefix;
}

bool runtime::RuntimeLog::isBackupCandidateForLog(const std::filesystem::directory_entry& entry,
                                            const LogFileState& logInfo)
{
    if (!entry.is_regular_file())
    {
        return false;
    }

    const std::string fileName = entry.path().filename().string();
    const std::string currentFileName = ExtractLogFileName(logInfo);

    if (fileName == currentFileName)
    {
        return false;
    }

    const std::string prefix = BuildBackupPrefix(logInfo);
    if (prefix.empty())
    {
        return false;
    }

    const std::string expectedPrefix = prefix + '_';
    if (fileName.rfind(expectedPrefix, 0) != 0)
    {
        return false;
    }

    return entry.path().extension() == ".log";
}

runtime::RuntimeLog::RuntimeLog() noexcept
    : m_switchLength(0)
    , m_switchLogArchive(0)
    , m_timerInterval(K_LOG_FILE_SWITCH_TIMER_INTERVAL)
    , m_logSuppressionDurationSec(K_LOG_SUPPRESSION_DURATION_SEC)
    , m_startTime(0)
    , m_nextBackupTime(0)
    , m_serviceTimerHandlerUpCaller(*this)
    , m_logSuppressorMap(nullptr)
{
    this->setTaskType(kLogType);
    this->setTaskID(1);
}

runtime::RuntimeLog::~RuntimeLog() noexcept
{
    Clear();
}

void runtime::RuntimeLog::HandleSwitchLogFile() noexcept
{
    // Define constants for better readability
    static constexpr time_t SECONDS_PER_DAY = 86400;
    static constexpr time_t SECONDS_PER_HOUR = 3600;

    const time_t now = std::time(nullptr);

    // If rotation is not enabled or period is invalid, return to avoid printing historical time
    if (m_switchLength <= 0 || m_nextBackupTime <= 0)
    {
        return;
    }

    if (m_nextBackupTime <= now)
    {
        // Calculate next backup time - use while to catch up after long downtime
        while (m_nextBackupTime <= now)
        {
            m_nextBackupTime += m_switchLength * SECONDS_PER_DAY;
        }

        // Format the next backup time for logging - with error handling
        char timeBuffer[64] = {0};
        std::tm localTimeInfo{};
        runtime::socket::LocalTime_r(localTimeInfo, m_nextBackupTime);

        if (std::strftime(timeBuffer, sizeof(timeBuffer), "%Y-%m-%d %H:%M:%S", &localTimeInfo) == 0)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to format time for log rotation");
            std::memcpy(timeBuffer, "UNKNOWN_TIME", sizeof("UNKNOWN_TIME"));
        }

        RUNTIME_CORE_RUN_INFO_LOG("Initiating log rotation cycle, time: {}", timeBuffer);

        // Process each log type
        for (std::int32_t logType = 1; logType < kMaxLogType; ++logType)
        {
            LogFileState& logInfo = m_aryLogInfo[logType];

            // Skip uninitialized types
            if (!logInfo.m_logType)
            {
                // Use FINE level to avoid log noise during normal operation
                RUNTIME_CORE_RUN_FINE_LOG("Skipping uninitialized log type {}", logType);
                continue;
            }

            // Skip recently backed up logs
            time_t elapsedSinceBackup = now - logInfo.m_lastBackupTime;
            if (logInfo.m_lastBackupHour == 0 &&
                elapsedSinceBackup <= SECONDS_PER_HOUR + m_timerInterval)
            {
                RUNTIME_CORE_RUN_FINE_LOG("Skipping recently backed up type {}", logType);
                continue;
            }

            // Skip empty files
            if (!logInfo.m_curFileSize)
            {
                RUNTIME_CORE_RUN_FINE_LOG("Skipping empty log file for type {}", logType);
                continue;
            }

            // Begin rotation
            RUNTIME_CORE_RUN_INFO_LOG("Rotating log type {}: {}", logType, logInfo.m_fullLogFileName.c_str());

            // Close current handle
            if (logInfo.m_hCurLogFile != RUNTIME_CORE_INVALID_HANDLE)
            {
                runtime::socket::Close(logInfo.m_hCurLogFile);
                logInfo.m_hCurLogFile = RUNTIME_CORE_INVALID_HANDLE;
            }

            // Attempt backup
            if (BackupFile(logInfo) != 0)
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Backup failed for type {}, attempting recovery...", logType);

                // Fallback: reopen original file
                logInfo.m_hCurLogFile = OpenLogFile(logInfo.m_fullLogFileName);
                if (logInfo.m_hCurLogFile == RUNTIME_CORE_INVALID_HANDLE)
                {
                    RUNTIME_CORE_RUN_ERROR_LOG("Failed recovery for type {}, logs will be lost!", logType);
                }
                continue;
            }

            // Open new file
            logInfo.m_hCurLogFile = OpenLogFile(logInfo.m_fullLogFileName);
            if (logInfo.m_hCurLogFile == RUNTIME_CORE_INVALID_HANDLE)
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Failed to open new log file for type {}", logType);
            }
            else
            {
                logInfo.m_curFileSize = 0; // Reset size counter
                RUNTIME_CORE_RUN_INFO_LOG("Successfully rotated type {}", logType);
            }
        }

        RUNTIME_CORE_RUN_INFO_LOG("Log rotation completed. Next cycle at {}", timeBuffer);
    }
}

void runtime::RuntimeLog::Clear() noexcept
{
    this->CancelTimer(&m_serviceTimerHandlerUpCaller);
    m_LogArchivePath.clear();

    for (auto& rLogInfo : m_aryLogInfo)
    {
        rLogInfo.Clear();
    }

    if (m_logSuppressorMap)
    {
        for (auto& it : *m_logSuppressorMap)
        {
            this->CancelTimer(it.second);
            RUNTIME_CORE_DELETE(it.second);
        }
        m_logSuppressorMap->clear();

        delete m_logSuppressorMap;
        m_logSuppressorMap = nullptr;
    }
}

std::int32_t runtime::RuntimeLog::InitLog(const std::list<LogParameter>& rLogParameterList) noexcept
{
    for (std::uint32_t logType = kMinLogType + 1; logType < kMaxLogType; ++logType)
    {
        if (m_aryLogInfo[logType].m_logType != 0)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Log system is already initialized, log type={}", logType);
            return -1;
        }
    }

    if (m_logSuppressorMap != nullptr)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Log system is already initialized");
        return -1;
    }

    const auto failAndReset = [this]() noexcept -> std::int32_t {
        this->Clear();
        return -1;
    };

    for (const auto& it : rLogParameterList)
    {
        // Validate log type
        if (it.m_logType <= kMinLogType || it.m_logType >= kMaxLogType)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Invalid log type: {}, valid range: {}-{}",
                      it.m_logType, kMinLogType + 1, kMaxLogType - 1);
            return failAndReset();
        }

        LogFileState& rLogInfo = m_aryLogInfo[it.m_logType];

        // Ensure log type is not already initialized
        if (rLogInfo.m_logType)
        {
            return failAndReset(); // Log type already initialized
        }

        if (it.m_logFilePath.isEmpty())
        {
            return failAndReset();
        }

        if (it.m_logFileName.isEmpty())
        {
            return failAndReset();
        }

        // Validate max log file size
        RUNTIME_CORE_ASSERT(it.m_maxLogFileSize > 0);

        // Initialize log info
        rLogInfo.m_logType = it.m_logType;
        rLogInfo.m_logTypeName = it.m_logTypeName;
        rLogInfo.m_logFileName = it.m_logFileName;
        rLogInfo.m_logFilePath = it.m_logFilePath;
        // Clamp to uint32_t range to avoid truncation
        std::size_t configuredMaxSize = it.m_maxLogFileSize;
        if (configuredMaxSize > static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max()))
        {
            RUNTIME_CORE_RUN_INFO_LOG("Max log file size {} exceeds limit {}, clamping",
                      configuredMaxSize, std::numeric_limits<std::uint32_t>::max());
            configuredMaxSize = std::numeric_limits<std::uint32_t>::max();
        }
        rLogInfo.m_maxLogFileSize = static_cast<std::uint32_t>(configuredMaxSize);
        rLogInfo.m_maxLogBackupNumber = it.m_maxLogBackupNumber;
        rLogInfo.m_logLevel = static_cast<std::uint32_t>(it.m_logLevel);

        // Ensure directory path ends with '/'
        if (!rLogInfo.m_logFilePath.empty() && rLogInfo.m_logFilePath.back() != '/')
        {
            rLogInfo.m_logFilePath += '/';
        }

        // Create the directory if it doesn't exist
        if (!EnsureDirectoryExists(rLogInfo.m_logFilePath.c_str()))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to create log directory: {}", rLogInfo.m_logFilePath.c_str());
            return failAndReset();
        }

        // Build full log file path
        std::filesystem::path logFilePath = rLogInfo.m_logFilePath.c_str();
        std::filesystem::path logFilePathName = rLogInfo.m_logFileName.c_str();
        std::filesystem::path fullPath = logFilePath / logFilePathName;
        fullPath += ".log";
        RuntimeString logFileName(fullPath.string().c_str());

        // Open log file
        rLogInfo.m_hCurLogFile = OpenLogFile(logFileName);

        if (RUNTIME_CORE_INVALID_HANDLE == rLogInfo.m_hCurLogFile)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to open log file: {}", logFileName.c_str());
            return failAndReset();
        }

        // Check if file exists and retrieve its size
        if (std::filesystem::exists(logFileName.c_str()))
        {
            std::error_code ec;
            rLogInfo.m_curFileSize = std::filesystem::file_size(logFileName.c_str(), ec);

            if (ec) // Error retrieving file size
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Failed to get file size for: {}, error: {}", logFileName.c_str(), ec.message().c_str());
            }
        }
        else
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Log file does not exist: {}", logFileName.c_str());
        }

        rLogInfo.m_fullLogFileName = logFileName;

        // Gather existing log backup files
        for (const auto& entry : std::filesystem::directory_iterator(rLogInfo.m_logFilePath.c_str()))
        {
            if (isBackupCandidateForLog(entry, rLogInfo))
            {
                const RuntimeString fileName(entry.path().string().c_str());
                rLogInfo.m_backFileNameList.push_back(fileName);
            }
        }
        /**
         * @clarity Sorting criteria
         * Clarify the sorting criteria for backup files, add comment:
         */
        // Sort backup files by name (which contains timestamp) to maintain chronological order
        rLogInfo.m_backFileNameList.sort();

    }

    const runtime::AppManager* appManager = runtime::AppManager::Instance();
    if (appManager == nullptr || appManager->getWorkRoot().empty())
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Error: WorkRoot is unavailable while initializing runtime log.");
        return failAndReset();
    }

    m_LogArchivePath = appManager->getWorkRoot();
    if (m_LogArchivePath.back() != '/')
    {
        m_LogArchivePath += '/';
    }
    m_LogArchivePath += RUNTIME_CORE_LOG_ARCHIVE_PATH;
    m_LogArchivePath += '/';

    // Configure handshake timeout
    std::uint32_t logSuppressionDurationSec = 0;
    if (-1 == Config::getProfileInteger("log_common", "log_suppression_duration_sec", logSuppressionDurationSec))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to read configuration item 'log_common/log_suppression_duration_sec'. Using default value instead.");
        logSuppressionDurationSec = K_LOG_SUPPRESSION_DURATION_SEC;
    }

    if (logSuppressionDurationSec < K_LOG_SUPPRESSION_DURATION_SEC)
    {
        RUNTIME_CORE_RUN_INFO_LOG("The provided handshake_time_out_value ({}) is smaller than the minimum required value ({}). Using the default value of {} instead.",
                  logSuppressionDurationSec, K_LOG_SUPPRESSION_DURATION_SEC, K_LOG_SUPPRESSION_DURATION_SEC);
        logSuppressionDurationSec = K_LOG_SUPPRESSION_DURATION_SEC;
    }
    m_logSuppressionDurationSec = logSuppressionDurationSec;

    // Initialize poll service reactor
    if (ServiceReactor::Init())
    {
        Clear();
        return -1; // Failed to initialize reactor
    }

    return 0; // Success
}

namespace
{
    class LogCommon
    {
    public:
        CFG_BIND_ATTR(log_create_log_period_switch, log_archive_switch, log_create_log_period)

        std::int32_t log_create_log_period_switch;
        std::int32_t log_archive_switch;
        std::int32_t log_create_log_period;
    }; // namespace
} // namespace

#define DEF_CREATE_LOG_PERIOD_SWITCH "log_create_log_period_switch"
#define DEF_LOG_ARCHIVE_SWITCH "log_archive_switch"
#define DEF_LOG_CREATE_LOG_PERIOD "log_create_log_period"

/**
 * @brief Initialize the logging system
 *
 * This function loads configuration, sets up timers, and initializes
 * time-related parameters. Called during log system startup and is
 * critical for proper logging operation.
 *
 * @return 0 on success, -1 on failure
 */
std::int32_t runtime::RuntimeLog::OnInit() noexcept
{
    // Define time constants
    static constexpr time_t SECONDS_PER_DAY = 86400;
    // static constexpr time_t SECONDS_PER_HOUR = 3600; // removed: unused
    static constexpr int DEFAULT_ROTATION_HOUR = 3;

    // Initialize poll service reactor
    if (ServiceReactor::OnInit())
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to initialize poll service reactor");
        return -1; // Error during initialization
    }

    // Load common log settings
    LogCommon logCommon{};
    if (runtime::Config::getProfileNode("log_common", logCommon))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to load 'log_common' profile node");
        return -1; // Configuration loading failed
    }

    // If log archiving is enabled, create archive directory
    if (logCommon.log_archive_switch)
    {
        if (!EnsureDirectoryExists(m_LogArchivePath.c_str()))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to create log archive directory: {} (non-fatal)",
                      m_LogArchivePath.c_str());
            // Explicitly note this is non-fatal
        }
        else
        {
            RUNTIME_CORE_RUN_INFO_LOG("Created log archive directory: {}", m_LogArchivePath.c_str());
        }
    }

    // Set initial time (3 AM of current date)
    tm now;
    runtime::socket::LocalTime_r(now, time(nullptr)); // Use local time instead of GMT to avoid timezone issues

    // Set time to 3 AM of current day
    now.tm_hour = DEFAULT_ROTATION_HOUR;
    now.tm_min = 0;
    now.tm_sec = 0;

    m_startTime = mktime(&now);

    // If current time has passed 3 AM, set to 3 AM tomorrow
    time_t currentTime = std::time(nullptr);
    if (m_startTime <= currentTime)
    {
        m_startTime += SECONDS_PER_DAY;
    }

    // Check if mktime failed
    if (m_startTime == static_cast<time_t>(-1))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to convert time to mktime");
        return -1; // Time calculation error
    }

    // Set log rotation period
    m_switchLength = logCommon.log_create_log_period;
    // Validate and clamp to reasonable range to avoid negative or zero causing time rollback
    if (m_switchLength <= 0)
    {
        RUNTIME_CORE_RUN_WARNING_LOG("Invalid log rotation period: {}, using default ({} day)",
                            m_switchLength, DEFAULT_ROTATION_PERIOD_DAYS);
        m_switchLength = DEFAULT_ROTATION_PERIOD_DAYS;
    }

    // Configure log creation period switch and timer
    if (logCommon.log_create_log_period_switch != 0 && m_switchLength > 0)
    {
        // Set timer to check every m_timerInterval seconds
        m_serviceTimerHandlerUpCaller.setTimer(m_timerInterval, m_timerInterval);

        // Calculate next backup time: start time + rotation period (days)
        m_nextBackupTime = m_startTime + static_cast<time_t>(m_switchLength) * SECONDS_PER_DAY;

        // Ensure next backup time is greater than start time
        while (m_nextBackupTime < m_startTime)
        {
            m_nextBackupTime += static_cast<time_t>(m_switchLength) * SECONDS_PER_DAY;
        }
    }

    /**
     * @validation Configuration validation
     * Add validation for critical configuration values, especially
     * time periods and intervals.
     */
    if (m_switchLength <= 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Invalid log rotation period: {}, using default ({} day)",
                  m_switchLength, DEFAULT_ROTATION_PERIOD_DAYS);
        m_switchLength = DEFAULT_ROTATION_PERIOD_DAYS;
    }

    m_logSuppressorMap = new (std::nothrow) LogSuppressorMap();
    if (m_logSuppressorMap)
    {
        runtime::MarkLogInitialized();
        return 0;
    }
    else
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to allocate memory for log suppressor map");
    }

    // Cancel the timer to avoid leaving a partially initialized log service.
    CancelTimer(&m_serviceTimerHandlerUpCaller);

    return -1;
}

std::int32_t runtime::RuntimeLog::OnExit() noexcept
{
    runtime::MarkLogUninitialized();
    Clear();

    return ServiceReactor::OnExit();
}

runtime::ServiceReactor::ChannelHandler* runtime::RuntimeLog::AllocateChannelServiceHandler() noexcept
{
    return new (std::nothrow) ServiceReactor::ChannelServiceHandler<runtime::RuntimeLog>(this->getChannelHandler(), *this, *this);
}

void runtime::RuntimeLog::OnTimeout(LogSuppressorTimer* logSuppressorTimer) noexcept
{
    m_logSuppressorMap->erase(logSuppressorTimer->getIterator());
    RUNTIME_CORE_DELETE(logSuppressorTimer);
}

void runtime::RuntimeLog::AddLogInfo(std::string& log, const SLogParam& param) const noexcept
{
    tm now{};
    constexpr const char* logInformation[] = {"UNKNOWN", "ERROR", "WARNING", "INFO", "FINE", "OFF"};

    const std::uint32_t safeLogLevel = (param.m_logLevel < std::size(logInformation))
        ? param.m_logLevel
        : 0;

    runtime::socket::LocalTime_r(now, time(nullptr));

    try
    {
        fmt::format_to(std::back_inserter(log), "{:04d}-{:02d}-{:02d} {:02d}:{:02d}:{:02d} {}-{} {} ",
                       now.tm_year + 1900, now.tm_mon + 1, now.tm_mday, now.tm_hour,
                       now.tm_min, now.tm_sec, std::filesystem::path(std::string(param.m_pszFileName, param.m_fileNameLen)).filename().string(),
                       param.m_fileLine, logInformation[safeLogLevel]);
    }
    catch (const std::exception& e)
    {
        // Enhanced exception information for debugging
        log += "-1: Format error: ";
        log += e.what();
    }
    catch (...)
    {
        log += "-1: Unknown exception in logging system";
    }
}

runtime::socket::handle_type runtime::RuntimeLog::OpenLogFile(const RuntimeString& logFileName) noexcept
{
    return runtime::socket::Open(logFileName.c_str(), O_WRONLY | O_APPEND | O_CREAT | O_TEXT);
}

/**
 * @documentation Method contract
 * Add comprehensive documentation for this central method:
 *
 * @brief Processes and routes a log message based on configuration
 * @param logType Type identifier for the log (must be > MIN and < MAX)
 * @param log Formatted log message content
 * @note Thread-safe and non-blocking in queue mode
 * @note Writes log records through the configured file sinks.
 */
void runtime::RuntimeLog::Log(const std::uint32_t logType, LogMessage& logMsg) noexcept
{
    RUNTIME_CORE_ASSERT(logType > kMinLogType && logType < kMaxLogType);

    logMsg.m_logType = logType;

    // Allocate memory for the message, checking if memory allocation is successful
    runtime::Message* message = runtime::prepareMessage(logMsg);

    if (message)
    {
        WriteLogToMQ(message);
    }
}

void runtime::RuntimeLog::WriteLogToMQ(runtime::Message* message) noexcept
{
    message->setMsgType(static_cast<std::uint16_t>(runtime::MSG_TYPE::kWriteLog));

    if (-1 == this->PostMsg(message))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to post log message to queue, discarding");
        runtime::deleteMessage(message);
    }
}

void runtime::RuntimeLog::processMessage(typename ServiceReactor::MessagePtr msg) noexcept
{
    // Validate input message pointer
    RUNTIME_CORE_ASSERT(msg);

    // Get message type once to avoid multiple calls
    const auto msgType = msg->getMsgType();

    switch (msgType)
    {
    RUNTIME_CORE_LIKELY_ATTR case static_cast<std::uint16_t>(MSG_TYPE::kWriteLog):
    {
        LogMessage logMsg;
        if (runtime::decodeMessage(logMsg, msg))
        {
            return;
        }

        if (logMsg.m_logSup && m_logSuppressorMap)
        {
            const RuntimeString writeFileName(logMsg.m_writeFileName.c_str(), logMsg.m_writeFileName.size());
            const LogSuppressorKey key(writeFileName, logMsg.m_writeFileLine);

            if (m_logSuppressorMap->find(key) != m_logSuppressorMap->end())
            {
                return;
            }

            struct LogSuppressorDeleter
            {
                void operator()(LogSuppressorTimer* p) const noexcept
                {
                    RUNTIME_CORE_DELETE(p);
                }
            };

            // RAII: Use unique_ptr to ensure cleanup on any exit path
            std::unique_ptr<LogSuppressorTimer, LogSuppressorDeleter> 
                timerGuard(RUNTIME_CORE_NEW(LogSuppressorTimer, *this));
            
            if (!timerGuard)
            {
                return;
            }

            try
            {
                auto [it, inserted] = m_logSuppressorMap->emplace(key, timerGuard.get());
                if (!inserted)
                {
                    return;  // unique_ptr automatically cleans up
                }

                timerGuard->UpdateIterator(it);

                if (this->setTimer(timerGuard.get(), m_logSuppressionDurationSec))
                {
                    m_logSuppressorMap->erase(it);
                    return;  // unique_ptr automatically cleans up
                }
                
                // Success: release ownership to the map/timer system
                (void)timerGuard.release();
            }
            catch (...)
            {
                // unique_ptr automatically cleans up on exception
                // If emplace succeeded before exception, we need to erase
                if (auto it = m_logSuppressorMap->find(key); it != m_logSuppressorMap->end())
                {
                    m_logSuppressorMap->erase(it);
                }
                return;
            }
        }

        const auto logType = logMsg.m_logType;
        if (logType > kMinLogType && logType < kMaxLogType)
        {
            LogFileState& rLogInfo = m_aryLogInfo[logType];

            WriteLogToFile(rLogInfo, logMsg.m_log.c_str(), logMsg.m_log.size());
        }
        break;
    }
    default:
    {
        // Forward unknown message types to parent handler
        ServiceReactor::processMessage(msg);
        break;
    }
    }
}

/**
 * @naming Function name clarity
 * Current name 'CheckFile' doesn't fully reflect that this function
 * actually reopens the file and resets its size counter. Consider
 * a more descriptive name like 'ResetAndReopenLogFile'.
 */
std::int32_t runtime::RuntimeLog::ResetAndReopenLogFile(LogFileState& rLogInfo) noexcept
{
    // Validate input - check if log file name is empty
    if (rLogInfo.m_fullLogFileName.empty())
    {
        RUNTIME_CORE_RUN_INFO_LOG("Log file name is empty");
        return -1;
    }

    // Check if the file exists
    if (runtime::socket::isFileExists(rLogInfo.m_fullLogFileName.c_str()))
    {
        // Close the current log file if it's open
        if (rLogInfo.m_hCurLogFile != RUNTIME_CORE_INVALID_HANDLE)
        {
            runtime::socket::Close(rLogInfo.m_hCurLogFile);
            rLogInfo.m_hCurLogFile = RUNTIME_CORE_INVALID_HANDLE;
        }

        // Recreate the directory structure for the log file
        if (!EnsureDirectoryExists(rLogInfo.m_logFilePath.c_str()))
        {
            // Check if directory exists despite mkdir failure
            if (!std::filesystem::exists(rLogInfo.m_logFilePath.c_str()))
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Failed to create directory and it doesn't exist: {}",
                          rLogInfo.m_logFilePath.c_str());
                return -1;
            }
            RUNTIME_CORE_RUN_ERROR_LOG("Directory creation failed but directory exists: {}",
                      rLogInfo.m_logFilePath.c_str());
        }

        // Open the log file again
        rLogInfo.m_hCurLogFile = OpenLogFile(rLogInfo.m_fullLogFileName);
        if (RUNTIME_CORE_INVALID_HANDLE == rLogInfo.m_hCurLogFile)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to open log file: {}", rLogInfo.m_fullLogFileName.c_str());
            return -1;
        }

        // Get actual file size instead of assuming 0
        std::error_code ec;
        rLogInfo.m_curFileSize = static_cast<std::uint32_t>(
            std::filesystem::file_size(rLogInfo.m_fullLogFileName.c_str(), ec));
        if (ec)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to get file size, assuming 0: {}", ec.message().c_str());
            rLogInfo.m_curFileSize = 0;
        }
    }

    return 0;
}

runtime::socket::s_size_t runtime::RuntimeLog::WriteLogToFile(LogFileState& logInfo, const char* log, const std::size_t logLen) noexcept
{
    RUNTIME_CORE_ASSERT(log);
    RUNTIME_CORE_ASSERT(logLen);

    // Validate input parameters
    if (!log || logLen == 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Invalid log parameters: null pointer or zero length");
        return -1;
    }

#if !defined(NDEBUG)
    // In debug mode, check and reopen the file if needed
    if (runtime::RuntimeLog::ResetAndReopenLogFile(logInfo) != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("File check failed for: {}", logInfo.m_fullLogFileName.c_str());
        // Continue execution as we'll check handle validity next
    }
#endif

    // Ensure the log file handle is valid
    if (logInfo.m_hCurLogFile == RUNTIME_CORE_INVALID_HANDLE)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Log file handle is invalid.");
        return -1;
    }

    // Write the log to the file
    runtime::socket::s_size_t res = runtime::socket::Write(logInfo.m_hCurLogFile, log, logLen);
    if (res == -1)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to write log to file: {}", logInfo.m_fullLogFileName.c_str());
        return -1;
    }

    // Update the current file size
    logInfo.m_curFileSize += logLen;

    // If the log file exceeds the maximum size, perform rotation
    if (logInfo.m_curFileSize > logInfo.m_maxLogFileSize)
    {
        runtime::socket::Close(logInfo.m_hCurLogFile);
        logInfo.m_hCurLogFile = RUNTIME_CORE_INVALID_HANDLE;

        // Perform log file backup rotation
        BackupFile(logInfo); // Continue even if backup fails (returns -1)

        // Attempt to open new log file
        logInfo.m_hCurLogFile = OpenLogFile(logInfo.m_fullLogFileName);

        // Recreate directories before retrying the open.
        if (logInfo.m_hCurLogFile == RUNTIME_CORE_INVALID_HANDLE)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to open log file, trying to create directories and retry");

            // Ensure directory structure exists
            (void)EnsureDirectoryExists(logInfo.m_logFilePath.c_str());

            // Second attempt to open the file
            logInfo.m_hCurLogFile = OpenLogFile(logInfo.m_fullLogFileName);

            if (logInfo.m_hCurLogFile == RUNTIME_CORE_INVALID_HANDLE)
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Failed to open log file after retry");
                return -1;
            }
        }

        logInfo.m_curFileSize = 0;
    }

    return res;
}

void runtime::RuntimeLog::getBackFileName(LogFileState& rLogInfo,
                                    const time_t now,
                                    RuntimeString& backupFileName) noexcept
{
    // Update the last backup timestamp
    rLogInfo.m_lastBackupTime = now;

    // Obtain local broken-down time (thread-safe)
    std::tm local_tm{};
    runtime::socket::LocalTime_r(local_tm, now);

    // Record the hour of backup for rollover logic
    rLogInfo.m_lastBackupHour = static_cast<std::uint32_t>(local_tm.tm_hour);

    // Format timestamp as "YYYYMMDD_HHMMSS" using fmt for reliability and simplicity
    // Add exception safety fallback to prevent noexcept violation
    std::string timestamp;
    try
    {
        timestamp = fmt::format("{:04d}{:02d}{:02d}_{:02d}{:02d}{:02d}",
                                local_tm.tm_year + 1900,
                                local_tm.tm_mon + 1,
                                local_tm.tm_mday,
                                local_tm.tm_hour,
                                local_tm.tm_min,
                                local_tm.tm_sec);
    }
    catch (...)
    {
        // Fallback to strftime if fmt::format fails (e.g., bad_alloc)
        char buf[32] = {0};
        if (std::strftime(buf, sizeof(buf), "%Y%m%d_%H%M%S", &local_tm) == 0)
        {
            // Last resort: use raw timestamp
            std::snprintf(buf, sizeof(buf), "TS_%ld", static_cast<long>(now));
        }
        timestamp.assign(buf);
        RUNTIME_CORE_RUN_ERROR_LOG("fmt::format failed in getBackFileName, using fallback");
    }

    // Estimate needed capacity: path + base name + '_' + timestamp + ".log"
    const size_t reserveSize =
        rLogInfo.m_logFilePath.size() +
        rLogInfo.m_logFileName.size() +
        1 + // underscore
        timestamp.size() +
        4 + // ".log"
        1;  // null-terminator safety

    backupFileName.reserve(reserveSize);

    // Build the backup filename
    backupFileName = rLogInfo.m_logFilePath;
    backupFileName += rLogInfo.m_logFileName;
    backupFileName += '_';
    backupFileName += timestamp.c_str();
    backupFileName.Append(RUNTIME_CORE_STR_PARAM(".log"));

    // Log the generated filename for diagnostics
    RUNTIME_CORE_RUN_INFO_LOG("Generated backup filename: {}", backupFileName.c_str());
}

std::int32_t runtime::RuntimeLog::BackupFile(LogFileState& logInfo) noexcept
{
    // Validate input parameters - verifies the filename is not empty
    if (logInfo.m_fullLogFileName.empty())
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Cannot backup file: empty filename");
        return -1;
    }

    // Check if source file exists before attempting operations - avoids unnecessary processing
    std::error_code ec;
    if (!std::filesystem::exists(logInfo.m_fullLogFileName.c_str(), ec))
    {
        if (ec)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Error checking if file exists: {} (error: {})",
                      logInfo.m_fullLogFileName.c_str(), ec.message().c_str());
        }
        else
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Source log file does not exist: {}", logInfo.m_fullLogFileName.c_str());
        }
        logInfo.m_curFileSize = 0;
        return 0; // Not an error, just nothing to backup
    }

    // Handles the case when backup is disabled - simply removes current log file
    if (logInfo.m_maxLogBackupNumber <= 0)
    {
        logInfo.m_curFileSize = 0;

        ec.clear();
        if (std::filesystem::remove(logInfo.m_fullLogFileName.c_str(), ec))
        {
            RUNTIME_CORE_RUN_INFO_LOG("Deleted log file: {}", logInfo.m_fullLogFileName.c_str());
        }
        else
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to delete log file: {} (error: {})",
                      logInfo.m_fullLogFileName.c_str(), ec.message().c_str());
        }
        return 0;
    }

    // Core logic: manages backup file count by removing oldest files when limit is reached
    while (static_cast<std::int32_t>(logInfo.m_backFileNameList.size()) >= logInfo.m_maxLogBackupNumber && !logInfo.m_backFileNameList.empty())
    {
        // Ensure list is sorted by timestamp (oldest first)
        logInfo.m_backFileNameList.sort();

        const auto& oldestFile = logInfo.m_backFileNameList.front();

        // Directly delete oldest file instead of archiving
        ec.clear();
        if (std::filesystem::remove(oldestFile.c_str(), ec))
        {
            RUNTIME_CORE_RUN_INFO_LOG("Deleted oldest backup file: {}", oldestFile.c_str());
        }
        else
        {
            // Even if physical deletion fails, remove from tracking list
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to delete oldest backup file: {} (error: {}), removing from list anyway",
                      oldestFile.c_str(), ec.message().c_str());
        }

        logInfo.m_backFileNameList.pop_front();
    }

    // Generate unique timestamped backup filename
    RuntimeString backupFileName;
    const time_t currentTime = std::time(nullptr);

    // Check for time() failure
    if (currentTime == static_cast<time_t>(-1))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to get current time for backup filename");
        return -1;
    }

    getBackFileName(logInfo, currentTime, backupFileName);

    // Loop prevention - avoids infinite loop when generating unique filenames
    // Use numeric suffix instead of modifying timestamp to preserve time accuracy
    std::int32_t fileIndex = 1;
    while (runtime::socket::isFileExists(backupFileName.c_str()))
    {
        // Generate base filename with original timestamp
        RuntimeString baseFileName;
        getBackFileName(logInfo, currentTime, baseFileName);
        
        // Remove ".log" suffix, add sequence number, then re-add ".log"
        // e.g., "run_log_20231125_100000.log" -> "run_log_20231125_100000_1.log"
        if (baseFileName.Size() > 4)
        {
            backupFileName.assign(baseFileName.c_str(), baseFileName.Size() - 4);  // Remove ".log"
            backupFileName += '_';
            backupFileName += std::to_string(fileIndex).c_str();
            backupFileName.Append(RUNTIME_CORE_STR_PARAM(".log"));
        }
        else
        {
            // Fallback: just append index
            backupFileName = baseFileName;
            backupFileName += '_';
            backupFileName += std::to_string(fileIndex).c_str();
        }
        
        ++fileIndex;

        if (fileIndex > MAX_BACKUP_FILENAME_ATTEMPTS)
        {
            RUNTIME_CORE_RUN_WARNING_LOG("Exceeded maximum attempts ({}) to generate unique filename, aborting backup",
                      MAX_BACKUP_FILENAME_ATTEMPTS);
            break;
        }
    }

    // Perform the actual rename operation with robust error handling
    ec.clear();
    std::filesystem::rename(logInfo.m_fullLogFileName.c_str(), backupFileName.c_str(), ec);
    if (ec)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to rename log file: {} to {} (error: {})",
                  logInfo.m_fullLogFileName.c_str(),
                  backupFileName.c_str(),
                  ec.message().c_str());

        // Recovery attempt - try to delete original file to allow for new log creation
        std::filesystem::remove(logInfo.m_fullLogFileName.c_str(), ec);
        return -1;
    }

    // Track the new backup file in the backup list
    logInfo.m_backFileNameList.push_back(backupFileName);
    logInfo.m_curFileSize = 0;

    return 0;
}

std::int32_t runtime::RuntimeLog::ArchiveFile(LogFileState& rLogInfo) noexcept
{
    // Check if backup list is empty (defensive programming)
    if (rLogInfo.m_backFileNameList.empty())
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Cannot archive: backup list is empty");
        return -1;
    }

    std::filesystem::path sourcePath(rLogInfo.m_backFileNameList.front().c_str());

    // Check if the source file exists
    std::error_code ec;
    if (!std::filesystem::exists(sourcePath, ec))
    {
        if (ec)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Error checking if file exists: {} (error: {})",
                      sourcePath.string(), ec.message().c_str());
        }
        else
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Source file does not exist: {}", sourcePath.string());
        }

        // Remove non-existent file from the list and return success
        rLogInfo.m_backFileNameList.pop_front();
        return 0;
    }

    if (m_switchLogArchive)
    {
        // Validate archive path
        if (m_LogArchivePath.empty())
        {
            RUNTIME_CORE_RUN_INFO_LOG("Archive path is empty, skipping archive operation");
        }
        else
        {
            // Construct the archive file name
            const std::filesystem::path sArchiveFileName = std::filesystem::path(m_LogArchivePath.c_str()) / sourcePath.filename();

            // Create archive directory if it doesn't exist
            ec.clear();
            std::filesystem::create_directories(sArchiveFileName.parent_path(), ec);
            if (ec)
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Failed to create archive directory: {} (error: {})",
                          sArchiveFileName.parent_path().string(), ec.message().c_str());
                // Continue execution as we'll try to copy anyway
            }

            // Attempt to copy the file to the archive location using error_code to avoid exceptions
            int retryCount = 0;

            do
            {
                ec.clear();
                std::filesystem::copy_file(sourcePath, sArchiveFileName,
                                           std::filesystem::copy_options::overwrite_existing, ec);

                if (!ec)
                    break; // Success, exit retry loop

                RUNTIME_CORE_RUN_ERROR_LOG("Copy attempt {} failed: {}", retryCount + 1, ec.message().c_str());
                // Exponential backoff: BASE_RETRY_DELAY_MS * (2^retryCount)
                std::this_thread::sleep_for(std::chrono::milliseconds(BASE_RETRY_DELAY_MS * (1 << retryCount)));
            } while (++retryCount < MAX_FILE_COPY_RETRIES);
        }
    }

    // Delete the original log file using error_code to avoid exceptions
    ec.clear();
    if (!std::filesystem::remove(sourcePath, ec))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to delete: {} (error: {})", sourcePath.string(), ec.message().c_str());
        return -1;
    }

    // Log the successful deletion
    RUNTIME_CORE_RUN_INFO_LOG("Successfully deleted original log file: {}", sourcePath.string());

    // Remove the archived file from the backup list
    rLogInfo.m_backFileNameList.pop_front();

    return 0;
}

runtime::RuntimeLog& runtime::RuntimeLog::Instance() noexcept
{
    // Meyer's Singleton: Static local object ensures thread-safe initialization
    // and proper destruction order (destroyed in reverse order of first use)
    static RuntimeLog logImpl;

    return logImpl;
}

runtime::RES_TYPE runtime::RuntimeLog::Exit(const EXIT_TASK_PARAM param) noexcept
{
    // Note: Clear() is now called in destructor, not here
    // This ensures proper cleanup when the object is destroyed
    return ServiceReactor::Exit(param);
}

void runtime::RuntimeLog::OnTimeout([[maybe_unused]] TaskTimerHandler<RuntimeLog>* serviceTimerHandlerUpCaller) noexcept
{
    HandleSwitchLogFile();
}


std::uint32_t runtime::RuntimeLog::GetnLogLevel(const std::uint32_t logType) const noexcept
{
    RUNTIME_CORE_ASSERT(logType > kMinLogType && logType < kMaxLogType);

    auto& logInfo = m_aryLogInfo[logType];

    if (RUNTIME_CORE_LIKELY(logInfo.m_logType == logType))
    {
        return logInfo.m_logLevel;
    }

    return kLevelOff;
}

bool runtime::RuntimeLog::isWriteLog(const std::uint32_t logType, const std::uint32_t logLevel) const noexcept
{
    RUNTIME_CORE_ASSERT(logType < kMaxLogType);

    auto& logInfo = m_aryLogInfo[logType];

    if (RUNTIME_CORE_LIKELY(logInfo.m_logType == logType))
    {
        return logLevel <= logInfo.m_logLevel;
    }

    return false;
}

void runtime::RuntimeLog::ChangeLogLevel(const std::uint32_t logLevel, const std::uint32_t logType) noexcept
{
    RUNTIME_CORE_ASSERT(logType < kMaxLogType);

    m_aryLogInfo[logType].m_logLevel = logLevel; // Not thread-safe, but acceptable for an auxiliary tool.
}

std::size_t runtime::RuntimeLog::getBackupFileCountForTest(const std::uint32_t logType) const noexcept
{
    if (logType >= kMaxLogType)
    {
        return 0;
    }

    return m_aryLogInfo[logType].m_backFileNameList.size();
}

bool runtime::RuntimeLog::ContainsBackupFileForTest(const std::uint32_t logType, const char* filePath) const noexcept
{
    if (!filePath || logType >= kMaxLogType)
    {
        return false;
    }

    const auto& backupList = m_aryLogInfo[logType].m_backFileNameList;
    return std::any_of(backupList.begin(), backupList.end(),
                       [filePath](const std::string& candidate) { return candidate == filePath; });
}

bool runtime::RuntimeLog::isLogTypeInitializedForTest(const std::uint32_t logType) const noexcept
{
    if (logType <= kMinLogType || logType >= kMaxLogType)
    {
        return false;
    }

    return m_aryLogInfo[logType].m_logType == logType;
}

std::size_t runtime::RuntimeLogTestAccessor::getBackupFileCount(const RuntimeLog& logImpl, const std::uint32_t logType) noexcept
{
    return logImpl.getBackupFileCountForTest(logType);
}

bool runtime::RuntimeLogTestAccessor::ContainsBackupFile(const RuntimeLog& logImpl,
                                                   const std::uint32_t logType,
                                                   const char* path) noexcept
{
    return logImpl.ContainsBackupFileForTest(logType, path);
}

bool runtime::RuntimeLogTestAccessor::isLogTypeInitialized(const RuntimeLog& logImpl,
                                                     const std::uint32_t logType) noexcept
{
    return logImpl.isLogTypeInitializedForTest(logType);
}

std::string runtime::RuntimeLogTestAccessor::getFullLogFileName(const RuntimeLog& logImpl, const std::uint32_t logType)
{
    if (logType >= kMaxLogType)
    {
        return {};
    }

    return logImpl.m_aryLogInfo[logType].m_fullLogFileName;
}

std::vector<std::string> runtime::RuntimeLogTestAccessor::getBackupFiles(const RuntimeLog& logImpl,
                                                                   const std::uint32_t logType)
{
    std::vector<std::string> results;
    if (logType >= kMaxLogType)
    {
        return results;
    }

    const auto& list = logImpl.m_aryLogInfo[logType].m_backFileNameList;
    results.assign(list.begin(), list.end());
    return results;
}

runtime::RuntimeLog::LogSuppressorKey::LogSuppressorKey(const RuntimeString& fileName, const std::uint32_t line) noexcept
    : m_fileName(fileName.c_str())
    , m_line(line)
{
}

bool runtime::RuntimeLog::LogSuppressorKey::operator<(const LogSuppressorKey& other) const noexcept
{
    if (m_line == other.m_line)
    {
        return m_fileName < other.m_fileName;
    }

    return m_line < other.m_line;
}

runtime::RuntimeLog::LogSuppressorTimer::LogSuppressorTimer(RuntimeLog& logImpl)
    : m_logImpl(logImpl)
    , m_it{}
{
}
