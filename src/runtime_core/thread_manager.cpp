// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"
#include "runtime_core/log.h"

#include <sys/prctl.h>   // For prctl (PR_SET_NAME)
#include <sys/sysinfo.h> // For get_nprocs()

#include <fcntl.h> // For O_CREAT/O_RDWR and fcntl
#include <filesystem>

#include "runtime_core/mutex/guard.h"      // For MutexGuard
#include "runtime_core/os/os_def.h"        // For kInvalidId, INVALID_THREAD_HANDLE (assuming)
#include "runtime_core/os/os_last_error.h"
#include "runtime_core/allocator.h"
#include "runtime_core/os/os_file.h"
#include "runtime_core/app_manager.h"

#include "runtime_core/thread_manager.h"
#include "runtime_core/os/os_signal.h"
#include <sys/stat.h>

namespace
{
    constexpr std::uint32_t kAffinityMagic = 0x52544341u; // "RTCA" — runtime_core affinity state file identifier
    constexpr std::uint32_t kAffinityVersion = 1u;

    struct SAffinitySharedState
    {
        std::uint32_t magic{0};
        std::uint32_t version{0};
        std::int32_t next_cpu{0};
    };

    std::string getAffinityStatePath() noexcept
    {
        auto* app = runtime::AppManager::Instance();
        if (app)
        {
            const auto& root = app->getWorkRoot();
            if (!root.empty())
            {
                return root + "/runtime_core_cpu_affinity.state";
            }
        }
        try
        {
            const auto tmp = std::filesystem::temp_directory_path();
            return (tmp / "runtime_core_cpu_affinity.state").string();
        }
        catch (...)
        {
            return "runtime_core_cpu_affinity.state";
        }
    }

    bool LockSharedFile(runtime::socket::handle_type handle) noexcept
    {
        struct flock fl{};
        fl.l_type = F_WRLCK;
        fl.l_whence = SEEK_SET;
        fl.l_start = 0;
        fl.l_len = 1;
        return ::fcntl(handle, F_SETLKW, &fl) == 0;
    }

    void UnlockSharedFile(runtime::socket::handle_type handle) noexcept
    {
        struct flock fl{};
        fl.l_type = F_UNLCK;
        fl.l_whence = SEEK_SET;
        fl.l_start = 0;
        fl.l_len = 1;
        (void)::fcntl(handle, F_SETLK, &fl);
    }

    void EnsureSharedAffinityState(const int cpuCount) noexcept
    {
        if (cpuCount <= 0)
        {
            return;
        }

        const std::string path = getAffinityStatePath();
        if (path.empty())
        {
            return;
        }

        runtime::socket::handle_type handle = runtime::socket::Open(path.c_str(), O_CREAT | O_RDWR, 0644);
        if (handle == RUNTIME_CORE_INVALID_HANDLE)
        {
            return;
        }

        if (!LockSharedFile(handle))
        {
            runtime::socket::Close(handle);
            return;
        }

        struct stat st{};
        if (runtime::socket::fstat(handle, &st) != 0 ||
            static_cast<std::uint64_t>(st.st_size) < sizeof(SAffinitySharedState))
        {
            if (runtime::socket::Truncate(handle, sizeof(SAffinitySharedState)) != 0)
            {
                UnlockSharedFile(handle);
                runtime::socket::Close(handle);
                return;
            }
        }

        void* map = runtime::socket::Mmap(handle, nullptr, sizeof(SAffinitySharedState), 0, true, false);
        if (!map)
        {
            UnlockSharedFile(handle);
            runtime::socket::Close(handle);
            return;
        }

        auto* state = static_cast<SAffinitySharedState*>(map);
        if (state->magic != kAffinityMagic || state->version != kAffinityVersion ||
            state->next_cpu < 0 || state->next_cpu >= cpuCount)
        {
            state->magic = kAffinityMagic;
            state->version = kAffinityVersion;
            state->next_cpu = 0;
        }

        (void)runtime::socket::MsyncSync(map, sizeof(SAffinitySharedState));
        (void)runtime::socket::Munmap(map, sizeof(SAffinitySharedState));
        UnlockSharedFile(handle);
        runtime::socket::Close(handle);
    }

    int AcquireSharedCpuIndex(const int cpuCount) noexcept
    {
        if (cpuCount <= 0)
        {
            return -1;
        }

        const std::string path = getAffinityStatePath();
        if (path.empty())
        {
            return -1;
        }

        runtime::socket::handle_type handle = runtime::socket::Open(path.c_str(), O_CREAT | O_RDWR, 0644);
        if (handle == RUNTIME_CORE_INVALID_HANDLE)
        {
            return -1;
        }

        if (!LockSharedFile(handle))
        {
            runtime::socket::Close(handle);
            return -1;
        }

        struct stat st{};
        if (runtime::socket::fstat(handle, &st) != 0 ||
            static_cast<std::uint64_t>(st.st_size) < sizeof(SAffinitySharedState))
        {
            if (runtime::socket::Truncate(handle, sizeof(SAffinitySharedState)) != 0)
            {
                UnlockSharedFile(handle);
                runtime::socket::Close(handle);
                return -1;
            }
        }

        void* map = runtime::socket::Mmap(handle, nullptr, sizeof(SAffinitySharedState), 0, true, false);
        if (!map)
        {
            UnlockSharedFile(handle);
            runtime::socket::Close(handle);
            return -1;
        }

        auto* state = static_cast<SAffinitySharedState*>(map);
        if (state->magic != kAffinityMagic || state->version != kAffinityVersion ||
            state->next_cpu < 0 || state->next_cpu >= cpuCount)
        {
            state->magic = kAffinityMagic;
            state->version = kAffinityVersion;
            state->next_cpu = 0;
        }

        const int cpu = state->next_cpu;
        int next = cpu + 1;
        if (next >= cpuCount)
        {
            next = 0;
        }
        state->next_cpu = next;

        (void)runtime::socket::MsyncSync(map, sizeof(SAffinitySharedState));
        (void)runtime::socket::Munmap(map, sizeof(SAffinitySharedState));
        UnlockSharedFile(handle);
        runtime::socket::Close(handle);
        return cpu;
    }
} // namespace
std::int32_t runtime::ThreadManager::ConfigurePosixAttributes(
    pthread_attr_t& attr,
    stack_size_type& stackSize,
    ThreadJoinPolicy policy) noexcept
{
    const auto pthreadMin = static_cast<stack_size_type>(PTHREAD_STACK_MIN);
    if (stackSize < pthreadMin)
    {
        RUNTIME_CORE_RUN_INFO_LOG("Stack size {} is less than PTHREAD_STACK_MIN ({}), adjusting", stackSize, pthreadMin);
        stackSize = pthreadMin;
    }

    int res = pthread_attr_setstacksize(&attr, stackSize);
    if (RUNTIME_CORE_UNLIKELY(res != 0))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Error setting thread stack with pthread attributes (code: {})", res);
        return res;
    }

    const int detachState = (policy == ThreadJoinPolicy::kJoinable)
                                ? PTHREAD_CREATE_JOINABLE
                                : PTHREAD_CREATE_DETACHED;

    res = pthread_attr_setdetachstate(&attr, detachState);
    if (RUNTIME_CORE_UNLIKELY(res != 0))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Error setting thread detach state with pthread attributes (code: {})", res);
        return res;
    }

    return 0;
}

std::int32_t runtime::ThreadManager::CreateThreadInternal(
    thread_handle& handle,
    stack_size_type& stackSize,
    ThreadJoinPolicy policy,
    std::unique_ptr<SThreadData>& threadData) noexcept
{
    pthread_attr_t attr;
    int res = pthread_attr_init(&attr);
    if (RUNTIME_CORE_UNLIKELY(res != 0))
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Error initializing pthread attributes, return: {}", res);
        return -1;
    }

    const int configureRes = ConfigurePosixAttributes(attr, stackSize, policy);
    if (RUNTIME_CORE_UNLIKELY(configureRes != 0))
    {
        pthread_attr_destroy(&attr);
        return -1;
    }

    auto* rawData = threadData.get();
    const int createRes = pthread_create(
        &handle,
        &attr,
        ThreadProc,
        rawData);

    pthread_attr_destroy(&attr);

    if (createRes != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Error creating pthread, stack size: {}, return code={}", stackSize, createRes);
        return -1;
    }

    threadData.release();
    return 0;
}

// ============================================================================
// ThreadHandle Implementation
// ============================================================================

runtime::ThreadManager::ThreadHandle::ThreadHandle() noexcept
    : m_handle(INVALID_THREAD_HANDLE)
{
}

runtime::ThreadManager::ThreadHandle::ThreadHandle(thread_handle h) noexcept
    : m_handle(h)
{
}

runtime::ThreadManager::ThreadHandle::~ThreadHandle() noexcept
{
    // Automatically join if still valid
    if (RUNTIME_CORE_LIKELY(isValid()))
    {
        const auto result = Join();
        if (RUNTIME_CORE_UNLIKELY(result != 0))
        {
            RUNTIME_CORE_RUN_WARNING_LOG("ThreadHandle destructor: Join failed with code {}", result);
        }
    }
}

runtime::ThreadManager::ThreadHandle::ThreadHandle(ThreadHandle&& other) noexcept
    : m_handle(other.m_handle)
{
    other.m_handle = INVALID_THREAD_HANDLE;
}

runtime::ThreadManager::ThreadHandle& runtime::ThreadManager::ThreadHandle::operator=(ThreadHandle&& other) noexcept
{
    if (this != &other)
    {
        // Join current thread before taking ownership
        if (RUNTIME_CORE_LIKELY(isValid()))
        {
            const auto result = Join();
            if (RUNTIME_CORE_UNLIKELY(result != 0))
            {
                RUNTIME_CORE_RUN_WARNING_LOG("ThreadHandle move assignment: Join failed with code {}", result);
            }
        }

        m_handle = other.m_handle;
        other.m_handle = INVALID_THREAD_HANDLE;
    }
    return *this;
}

std::int32_t runtime::ThreadManager::ThreadHandle::Join() noexcept
{
    return JoinAndCloseThread(m_handle);
}

void runtime::ThreadManager::ThreadHandle::Detach() noexcept
{
    if (RUNTIME_CORE_UNLIKELY(!isValid()))
    {
        return;
    }

    pthread_detach(m_handle);

    m_handle = INVALID_THREAD_HANDLE;
}

bool runtime::ThreadManager::ThreadHandle::isValid() const noexcept
{
    return m_handle != INVALID_THREAD_HANDLE;
}

runtime::ThreadManager::thread_handle runtime::ThreadManager::ThreadHandle::Get() const noexcept
{
    return m_handle;
}

runtime::ThreadManager::thread_handle& runtime::ThreadManager::ThreadHandle::getRef() noexcept
{
    return m_handle;
}

void runtime::ThreadManager::ThreadHandle::swap(ThreadHandle& other) noexcept
{
    std::swap(m_handle, other.m_handle);
}

// ============================================================================
// ThreadManager Implementation
// ============================================================================

runtime::ThreadManager::ThreadManager() noexcept
{
    Init(); // Constructor calls Init(), typical for singletons that need initialization.
}

runtime::ThreadManager& runtime::ThreadManager::Instance() noexcept
{
    static ThreadManager threadManager;

    return threadManager;
}

/**
 * @improvement Error handling and return codes
 *
 * Current implementation always returns 0 regardless of success/failure.
 * Define meaningful return codes and handle potential API failures.
 *
 * Example:
 * enum class InitResult {
 *     SUCCESS = 0,
 *     PROCESSORS_DETECTION_FAILED = -1,
 *     UNSUPPORTED_PLATFORM = -2
 * };
 */
void runtime::ThreadManager::Init() noexcept
{
    // Reset affinity state
    m_curProcessorsNo = 0; // Should be guarded by mutex if Init can be called concurrently (unlikely for singleton init)
    m_affinitySet.clear();  // Same as above, though typically Init is called once.

    m_processors = ::get_nprocs();

    if (RUNTIME_CORE_UNLIKELY(m_processors <= 0))
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Invalid processor count detected, using default value of 1");
        m_processors = 1;
    }

    EnsureSharedAffinityState(m_processors);
}

std::int32_t runtime::ThreadManager::CreateThread(thread_handle& h, ThreadFunc func, void* args, stack_size_type stackSize, ThreadJoinPolicy stat) noexcept
{
    // Using std::unique_ptr for SThreadData is good for exception safety and resource management.
    auto threadData = std::make_unique<SThreadData>(std::move(func), args);

    // Ensure minimum stack size across all platforms
    if (RUNTIME_CORE_UNLIKELY(stackSize < kMinStackSize))
    {
        stackSize = kMinStackSize;
    }

    return CreateThreadInternal(h, stackSize, stat, threadData);
}

// ============================================================================
// Thread Cleanup - Zero overhead inline function (no RAII stack cost)
// ============================================================================
namespace
{
    inline void ThreadCleanup() noexcept
    {
        runtime::ThreadManager::Instance().UnregisterThread(runtime::socket::ThreadSelf());
    }

    // Common thread execution logic - returns true on success
    inline void ExecuteThreadFunc(runtime::ThreadManager::SThreadData* threadData) noexcept
    {
        if (RUNTIME_CORE_UNLIKELY(!threadData))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("ThreadProc received null thread data");
            return;
        }

        // Extract to local variables for compiler optimization
        const auto func = threadData->func;
    void* const args = threadData->args;

    // Immediately release startup data
    delete threadData;

    if (RUNTIME_CORE_UNLIKELY(!func))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("ThreadProc received null function");
            return;
    }

    try
    {
        func(args);
    }
    catch (const std::exception& e)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Exception caught in thread: {}", e.what());
    }
    catch (...)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Unknown exception caught in thread");
    }
    }
} // anonymous namespace

void* runtime::ThreadManager::ThreadProc(void* param) noexcept
{
    sigset_t mask;
    if (runtime::socket::BuildWorkerThreadSignalMask(&mask) != 0
        || pthread_sigmask(SIG_BLOCK, &mask, nullptr) != 0)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Failed to block signals in worker thread");
    }

    ExecuteThreadFunc(static_cast<SThreadData*>(param));
    ThreadCleanup();
    return nullptr;
}

void runtime::ThreadManager::setAffinity() noexcept
{
    const runtime::socket::thread_type threadID = runtime::socket::ThreadSelf();
    int processorToUse = -1;
    bool needSetAffinity = false;

    // Insert and pick CPU index under the same lock to avoid races on both
    {
        const MutexGuard guard(m_mutex);
        const auto [iter, inserted] = m_affinitySet.insert(threadID);
        if (inserted)
        {
            processorToUse = AcquireSharedCpuIndex(m_processors);
            if (processorToUse < 0)
            {
                // Fallback to per-process round-robin if shared allocator is unavailable.
                processorToUse = m_curProcessorsNo++;
                if (m_curProcessorsNo >= m_processors)
                {
                    m_curProcessorsNo = 0; // Wrap around.
                }
            }
            needSetAffinity = true;
        }
    }

    if (!needSetAffinity)
    {
        return; // Already set for this thread
    }

    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    if (processorToUse >= 0 && processorToUse < CPU_SETSIZE)
    {
        CPU_SET(static_cast<std::uint32_t>(processorToUse), &cpuset);
        if (::pthread_setaffinity_np(::pthread_self(), sizeof(cpu_set_t), &cpuset) != 0)
        {
            RUNTIME_CORE_SYS_ERROR_LOG("pthread_setaffinity_np error for processor {} and thread ID {}",
                              processorToUse, threadID);
        }
    }
    else
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Calculated processor index {} is out of valid range for CPU_SET.", processorToUse);
    }
}

void runtime::ThreadManager::UnregisterThread(const runtime::socket::thread_type threadID) noexcept
{
    const MutexGuard guard(m_mutex); // Protects m_affinitySet.
    m_affinitySet.erase(threadID);
}

void runtime::ThreadManager::setCurrentThreadName(const char* name) noexcept
{
    if (!name || name[0] == '\0')
    {
        return; // Silently ignore empty names
    }

    constexpr size_t MAX_NAME_LEN = 15;
    char truncatedName[MAX_NAME_LEN + 1];

    std::strncpy(truncatedName, name, MAX_NAME_LEN);
    truncatedName[MAX_NAME_LEN] = '\0';

    if (::prctl(PR_SET_NAME, truncatedName) != 0)
    {
        RUNTIME_CORE_RUN_WARNING_LOG("Failed to set thread name on Linux");
    }
}

std::int32_t runtime::ThreadManager::JoinAndCloseThread(thread_handle& h) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(h == INVALID_THREAD_HANDLE))
    {
        return 0; // Already invalid, nothing to do
    }

    const thread_handle hTemp = h;
    h = INVALID_THREAD_HANDLE; // Invalidate immediately to prevent double-join

    if (const int res = pthread_join(hTemp, nullptr); res != 0)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("pthread_join failed: {}", res);
        return -1;
    }

    return 0;
}
