// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"

#include <filesystem>
#include "runtime_core/project_macros.h"
#include "runtime_core/log.h"

#include "runtime_core/configure/configure.h"
#include "runtime_core/dispatcher/dispatcher_center.h"
#include "runtime_core/runtime_log.h"

#include <sys/eventfd.h>
#include <poll.h>
#include <unistd.h>

#include "runtime_core/app_manager.h"

namespace
{
    bool isDirectoryPresent(const std::filesystem::path& path) noexcept
    {
        std::error_code ec;
        return std::filesystem::is_directory(path, ec);
    }

    bool ensureDirectoryPresent(const std::filesystem::path& path) noexcept
    {
        std::error_code ec;
        if (std::filesystem::is_directory(path, ec))
        {
            return true;
        }

        if (ec)
        {
            return false;
        }

        std::filesystem::create_directories(path, ec);
        return !ec && std::filesystem::is_directory(path, ec);
    }
} // namespace

runtime::AppManager* runtime::AppManager::m_appManager = nullptr;
std::uint16_t runtime::AppManager::m_nodeType = kInvalidType;
std::uint16_t runtime::AppManager::m_nodeID = kInvalidId;

runtime::AppManager::AppManager() noexcept
{
    m_appManager = this;
}

runtime::AppManager::~AppManager() noexcept
{
    CleanupShutdownWakeup();
    m_appManager = nullptr;
}

bool runtime::AppManager::InitShutdownWakeup() noexcept
{
    if (m_shutdownEventFd != RUNTIME_CORE_INVALID_HANDLE)
    {
        return true;
    }

    m_shutdownEventFd = ::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    return m_shutdownEventFd != RUNTIME_CORE_INVALID_HANDLE;
}

void runtime::AppManager::CleanupShutdownWakeup() noexcept
{
    if (m_shutdownEventFd != RUNTIME_CORE_INVALID_HANDLE)
    {
        (void)::close(m_shutdownEventFd);
        m_shutdownEventFd = RUNTIME_CORE_INVALID_HANDLE;
    }
}

void runtime::AppManager::SignalShutdownWakeup() noexcept
{
    if (m_shutdownEventFd != RUNTIME_CORE_INVALID_HANDLE)
    {
        const std::uint64_t wakeupValue = 1;
        ssize_t writeResult = 0;
        do
        {
            writeResult = ::write(m_shutdownEventFd, &wakeupValue, sizeof(wakeupValue));
        } while (writeResult == -1 && errno == EINTR);
    }
}

bool runtime::AppManager::WaitForShutdownWakeup(const std::int32_t timeoutSeconds) noexcept
{
    if (m_shutdownEventFd == RUNTIME_CORE_INVALID_HANDLE)
    {
        return false;
    }

    ::pollfd shutdownPollFd{};
    shutdownPollFd.fd = m_shutdownEventFd;
    shutdownPollFd.events = POLLIN;
    const auto clampedSeconds = std::clamp(timeoutSeconds, 0, std::numeric_limits<std::int32_t>::max() / 1000);
    const int timeoutMs = clampedSeconds * 1000;

    for (;;)
    {
        shutdownPollFd.revents = 0;
        const int pollResult = ::poll(&shutdownPollFd, 1, timeoutMs);
        if (pollResult == 0)
        {
            return false;
        }

        if (pollResult > 0)
        {
            if ((shutdownPollFd.revents & POLLIN) != 0)
            {
                std::uint64_t wakeupValue = 0;
                ssize_t readResult = 0;
                do
                {
                    readResult = ::read(m_shutdownEventFd, &wakeupValue, sizeof(wakeupValue));
                } while (readResult == -1 && errno == EINTR);
                return true;
            }

            if ((shutdownPollFd.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0)
            {
                setAppExitFlag();
                return true;
            }
        }

        if (errno == EINTR)
        {
            if (!m_appRunning.load(std::memory_order_acquire))
            {
                return true;
            }
            continue;
        }

        setAppExitFlag();
        return true;
    }
}

void runtime::AppManager::RollbackInit() noexcept
{
    if (!m_lifecycle.initInProgress)
    {
        return;
    }

    m_lifecycle.initInProgress = false;
    m_lifecycle.initCommitted = false;
    (void)Exit();
}

std::int32_t runtime::AppManager::RunLoop() noexcept
{
    // Configure garbage reclaim interval
    std::int32_t garbageReclaimInterval = kHandleEventsTimeout;

    if (Config::getProfileInteger("sys_param", "garbage_reclaim_interval", garbageReclaimInterval) != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Can't read 'sys_param/garbage_reclaim_interval' configuration, using default value.");
        garbageReclaimInterval = kHandleEventsTimeout;
    }

    // Clamp to a sane range [1, 3600] seconds (<=0 falls back to default)
    constexpr std::int32_t K_MAX_GARBAGE_RECLAIM_INTERVAL = 3600;
    if (garbageReclaimInterval <= 0)
    {
        garbageReclaimInterval = kHandleEventsTimeout;
    }
    else
    {
        garbageReclaimInterval = std::clamp(garbageReclaimInterval, 1, K_MAX_GARBAGE_RECLAIM_INTERVAL);
    }

    RUNTIME_CORE_RUN_DEBUG_LOG("Using garbage_reclaim_interval = {} seconds", garbageReclaimInterval);

    while (m_appRunning.load(std::memory_order_acquire))
    {
        if (WaitForShutdownWakeup(garbageReclaimInterval))
        {
            break;
        }

        this->OnIdle();
    }

    RUNTIME_CORE_RUN_INFO_LOG("Event loop exited");
    return 0;
}

void runtime::AppManager::setAppExited() noexcept
{
    m_appRunning.store(false, std::memory_order_release);
    SignalShutdownWakeup();
}

void runtime::AppManager::setAppExitFlag() noexcept
{
    m_appRunning.store(false, std::memory_order_release);
}

void runtime::AppManager::CloseStandardStreams() noexcept
{
    // Redirect standard streams to /dev/null to avoid FD reuse issues.
    int fd = ::open("/dev/null", O_RDWR | O_CLOEXEC);
    if (fd >= 0)
    {
        (void)::dup2(fd, STDIN_FILENO);
        (void)::dup2(fd, STDOUT_FILENO);
        (void)::dup2(fd, STDERR_FILENO);
        if (fd > STDERR_FILENO)
        {
            (void)::close(fd);
        }
    }
}

std::int32_t runtime::AppManager::Init(const std::int32_t argc, char* argv[]) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(m_lifecycle.initInProgress || m_lifecycle.initCommitted || m_lifecycle.exitStarted))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("AppManager::Init called in invalid lifecycle state");
        return -1;
    }

    m_lifecycle.initInProgress = true;
    m_appRunning.store(true, std::memory_order_release);

    // Validate command line arguments
    // Note: C++ standard guarantees argc >= 1, but we check for safety
    if (RUNTIME_CORE_UNLIKELY(argc < 1 || !argv || !argv[0]))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Invalid arguments: argc={}, argv={}", argc, static_cast<const void*>(argv));
        m_lifecycle.initInProgress = false;
        return -1;
    }

    // Extract and cache process name to avoid multiple argv[0] accesses
    const char* procName = argv[0];
    if (RUNTIME_CORE_UNLIKELY(!procName || procName[0] == '\0'))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Invalid or empty process name");
        m_lifecycle.initInProgress = false;
        return -1;
    }
    // Strip path and extension from argv[0].
    m_processName = std::filesystem::path(procName).stem().string();

    // ParseArgs validates WORK_ROOT, node type, and node ID.
    if (RUNTIME_CORE_UNLIKELY(ParseArgs(argc, argv) != 0))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("ParseArgs failed");
        m_lifecycle.initInProgress = false;
        return -1;
    }

    if (RUNTIME_CORE_UNLIKELY(!InitShutdownWakeup()))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to initialize shutdown wakeup primitive.");
        m_lifecycle.initInProgress = false;
        return -1;
    }

// Set up logging system unless explicitly disabled
#ifndef DISABLE_LOGGING
    if (RUNTIME_CORE_UNLIKELY(InitLog() != 0))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("InitLog failed, exiting application startup.");
        RollbackInit();
        return -1;
    }
    m_lifecycle.logInitialized = true;
#endif

    // Call derived class's initialization hook
    if (RUNTIME_CORE_UNLIKELY(-1 == OnInit()))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("OnInit failed, exiting application startup.");
        RollbackInit();
        return -1;
    }
    m_lifecycle.onInitCompleted = true;
    m_lifecycle.dispatcherTasksStarted = true;

    m_lifecycle.initInProgress = false;
    m_lifecycle.initCommitted = true;

    // Final startup message indicating successful initialization
    RUNTIME_CORE_RUN_INFO_LOG("Application startup successful. Node Type: {}, Node ID: {}",
                     getNodeType(), getNodeID());

    return 0;
}

std::int32_t runtime::AppManager::Exit() noexcept
{
    if (m_lifecycle.exitStarted)
    {
        return 0;
    }

    m_lifecycle.exitStarted = true;
    setAppExited();

    // Track overall exit status
    std::int32_t exitStatus = 0;

    // Call derived class exit handler
    if (m_lifecycle.onInitCompleted && RUNTIME_CORE_UNLIKELY(OnExit() != 0))
    {
        RUNTIME_CORE_RUN_WARNING_LOG("OnExit() reported errors during shutdown");
        exitStatus = -1;
    }
    m_lifecycle.onInitCompleted = false;

    // Destroy dispatcher tasks
    if (m_lifecycle.dispatcherTasksStarted)
    {
        DestroyDispatcherTasks();
        m_lifecycle.dispatcherTasksStarted = false;
    }

    // Log final message before shutting down logging system
    if (m_lifecycle.logInitialized)
    {
        RUNTIME_CORE_RUN_DEBUG_LOG("Application shutdown completed with status: {}", exitStatus == 0 ? "SUCCESS" : "ERRORS");
    }

    // Shutdown logging system at the very end
    if (m_lifecycle.logInitialized)
    {
        ExitLog();
        m_lifecycle.logInitialized = false;
    }

    CleanupShutdownWakeup();
    m_lifecycle.Reset();
    m_appRunning.store(false, std::memory_order_release);

    return exitStatus;
}

std::int32_t runtime::AppManager::OnInit() noexcept
{
    return 0;
}

std::int32_t runtime::AppManager::OnExit() noexcept
{
    // Base implementation: no cleanup needed
    // std::string members will be automatically destroyed
    // Override in derived classes for custom cleanup
    return 0;
}

void runtime::AppManager::OnIdle() noexcept
{
}

std::int32_t runtime::AppManager::OnParam([[maybe_unused]] const runtime::RuntimeString& option, [[maybe_unused]] const runtime::RuntimeString& argument) noexcept
{
    return 0;
}

std::int32_t runtime::AppManager::ParseArgs(const int argc, char* argv[]) noexcept
{
    if (argc < 1 || !argv)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Invalid arguments: argc={}, argv={}", argc, static_cast<const void*>(argv));
        return -1;
    }

    for (int i = 1; i < argc; ++i)
    {
        if (!argv[i])
        {
            continue;
        }

        RuntimeString opt(argv[i]);
        if (i + 1 >= argc || !argv[i + 1])
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Error: Option '{}' missing value", argv[i]);
            return -1;
        }

        const char* val = argv[++i];

        if (opt == "-H" || opt == "--home" || opt == "--work-root")
        {
            m_workRoot = val;
        }
        else if (opt == "-n" || opt == "--node-id")
        {
            m_nodeID = static_cast<std::uint16_t>(std::strtoul(val, nullptr, 10));
        }
        else if (opt == "-t" || opt == "--node-type")
        {
            m_nodeType = static_cast<std::uint16_t>(std::strtoul(val, nullptr, 10));
        }
        else
        {
            if (OnParam(opt, RuntimeString(val)) != 0)
            {
                return -1;
            }
        }
    }

    if (m_workRoot.empty())
    {
        const char* env = std::getenv("WORK_ROOT");
        if (env)
        {
            m_workRoot = env;
        }

        if (m_workRoot.empty())
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Error: 'WORK_ROOT' not set via -H or WORK_ROOT env var");
            return -1;
        }
    }

    if (RUNTIME_CORE_UNLIKELY(!isDirectoryPresent(m_workRoot)))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Error: Work directory does not exist: '{}'", m_workRoot.c_str());
        return -1;
    }

    if (m_nodeType == kInvalidType || m_nodeID == kInvalidId)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Error: Node type or ID not set. Use -t <type> -n <id>");
        return -1;
    }
    
    return 0;
}

namespace
{
    class AppLogParameter
    {
    public:
        CFG_BIND_ATTR(max_file_size, max_backup_number, log_level, name)

        std::int32_t max_file_size;
        std::int32_t max_backup_number;
        std::int32_t log_level;
        runtime::RuntimeString name;
    };
} // anonymous namespace

std::int32_t runtime::AppManager::InitLog() noexcept
{
    const std::string& workDataRoot = getWorkRoot();

    if (RUNTIME_CORE_UNLIKELY(workDataRoot.empty()))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Error: WorkRoot is empty. Please set WORK_ROOT.");
        return -1;
    }

    // Check if work data directory exists
    if (RUNTIME_CORE_UNLIKELY(!isDirectoryPresent(workDataRoot)))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Error: Work data directory does not exist: {}", workDataRoot.c_str());
        return -1;
    }

    // Validate process name is not empty (required for log path)
    if (RUNTIME_CORE_UNLIKELY(m_processName.empty()))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Error: Process name is empty, cannot construct log path.");
        return -1;
    }

    // Construct log path with pre-allocation for efficiency
    // Estimate: workDataRoot + "/log/" + processName + "-" + nodeID + "/" ≈ workDataRoot + 50
    std::string logPath;
    logPath.reserve(workDataRoot.size() + m_processName.size() + 50);
    logPath = workDataRoot;
    logPath += "/log";

    // Ensure log directory exists
    if (!isDirectoryPresent(logPath))
    {
        if (RUNTIME_CORE_UNLIKELY(!ensureDirectoryPresent(logPath)))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Error: Failed to create log directory: {}", logPath.c_str());
            return -1;
        }
    }

    // Append process-specific path components
    logPath += '/';
    logPath += m_processName;
    logPath += '-';
    logPath += std::to_string(m_nodeID);
    logPath += '/';

    // Construct log file prefix
    // Estimate: "log-" + node_type(max 5 digits) + "-" + node_id(max 5 digits) + "-" ≈ 20 chars
    std::string logPrefix;
    logPrefix.reserve(20);
    logPrefix = "log-";
    logPrefix += std::to_string(m_nodeType);
    logPrefix += '-';
    logPrefix += std::to_string(m_nodeID);
    logPrefix += '-';

    // Retrieve log configuration
    std::list<AppLogParameter> lstLogParam;
    const auto cfgResult = Config::getProfileList("log", lstLogParam);
    if (RUNTIME_CORE_UNLIKELY(cfgResult != 0))
    {
        // Configuration parsing failed or section not found
        RUNTIME_CORE_RUN_ERROR_LOG("Warning: Failed to load 'log' configuration (error code: {}), using defaults.", cfgResult);
        // Continue with empty list - will be caught by the check below
    }

    // Check whether there is a valid log configuration
    if (RUNTIME_CORE_UNLIKELY(lstLogParam.empty()))
    {
        RUNTIME_CORE_RUN_INFO_LOG("Warning: No log configuration found in 'log' section, using defaults.");
        // Could add default log configuration here if needed
    }

    std::list<RuntimeLog::LogParameter> logParameterList;
    for (const auto& param : lstLogParam)
    {
        // Validate numeric parameters
        if (RUNTIME_CORE_UNLIKELY(param.max_file_size < 0))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Warning: Invalid max_file_size ({}) for log '{}', skipping.",
                             param.max_file_size, param.name.c_str());
            continue;
        }

        if (RUNTIME_CORE_UNLIKELY(param.max_backup_number < 0))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Warning: Invalid max_backup_number ({}) for log '{}', skipping.",
                             param.max_backup_number, param.name.c_str());
            continue;
        }

        if (RUNTIME_CORE_UNLIKELY(param.log_level < 0))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Warning: Invalid log_level ({}) for log '{}', skipping.",
                             param.log_level, param.name.c_str());
            continue;
        }

        RuntimeLog::LogParameter logParameter;

        logParameter.m_logFileName = logPrefix + param.name.c_str();
        logParameter.m_logFilePath = logPath + param.name.c_str();
        logParameter.m_logTypeName = param.name.c_str();
        logParameter.m_maxLogFileSize = static_cast<std::size_t>(param.max_file_size);
        logParameter.m_maxLogBackupNumber = param.max_backup_number;
        logParameter.m_logLevel = param.log_level;
        logParameter.m_logType = getLogType(param.name.c_str());

        // Handle unknown log type
        if (RUNTIME_CORE_UNLIKELY(logParameter.m_logType == kUnknownLogType))
        {
            RUNTIME_CORE_RUN_INFO_LOG("Warning: Unknown log type: '{}', skipping this log configuration. "
                             "Valid types: run_log, inf_log, stat_log", param.name.c_str());
            continue;
        }

        // Safe push_back with exception safety consideration
        // Note: In noexcept context, std::terminate would be called if push_back throws
        // This is acceptable as memory exhaustion is a critical failure
        logParameterList.push_back(logParameter);
    }

    // Check whether there are valid log parameters
    if (RUNTIME_CORE_UNLIKELY(logParameterList.empty()))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Error: No valid log parameters found.");
        return -1;
    }

    // Initialize logging
    if (RUNTIME_CORE_UNLIKELY(RuntimeLog::Instance().InitLog(logParameterList)))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to initialize logging system.");
        return -1;
    }

    return 0; // Success
}

void runtime::AppManager::ExitLog() noexcept
{
    RuntimeLog& rLogDemon = RuntimeLog::Instance();

    rLogDemon.Exit(EXIT_TASK_PARAM::kStopTask);
    rLogDemon.Exit(EXIT_TASK_PARAM::kExitTask);
    // Note: RuntimeLog is a singleton, no need to delete
}

void runtime::AppManager::DestroyDispatcherTasks() noexcept
{
    std::list<TaskInterface*> destroyTaskLst;
    DispatcherCenter::Instance().Exit(destroyTaskLst);
    DispatcherCenter::Instance().Destroy(destroyTaskLst);
}

std::uint32_t runtime::AppManager::getLogType(const runtime::RuntimeString& logTypeName) noexcept
{
    runtime::RuntimeString name = logTypeName;
    
    name.Trim();
    name.MakeLower();

    if (name == "run_log")
    {
        return kRunLogType;
    }

    if (name == "inf_log")
    {
        return kInterfaceLogType;
    }

    if (name == "stat_log")
    {
        return kStatisticLogType;
    }

    RUNTIME_CORE_RUN_INFO_LOG("unknown log type: {}", name.c_str());
    return kUnknownLogType;
}

runtime::PROT_TYPE runtime::AppManager::getProtType(const runtime::RuntimeString& type) const noexcept
{
    runtime::RuntimeString normalizedType = type;
    normalizedType.Trim();
    normalizedType.MakeLower();

    if (normalizedType == "tcp")
    {
        return PROT_TYPE::kTcp;
    }

    if (normalizedType == "udp")
    {
        return PROT_TYPE::kUdp;
    }

    RUNTIME_CORE_RUN_ERROR_LOG("Protocol type config value '{}' error, only can be 'tcp'/'udp'", type.c_str());
    return PROT_TYPE::kUnknown;
}

namespace
{
} // anonymous namespace
