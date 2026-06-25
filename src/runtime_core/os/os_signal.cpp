// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/log.h"
#include "runtime_core/app_manager.h"
#include "runtime_core/os/os_last_error.h"
#include "runtime_core/os/os_signal.h"

#include <csignal>

namespace
{
    constexpr int TERMINATION_SIGNALS[] = {
        SIGINT, SIGTERM, SIGHUP
    };
    constexpr std::size_t TERMINATION_SIGNALS_COUNT = std::size(TERMINATION_SIGNALS);

    // Application-specific signals (USR1, USR2)
    constexpr int USER_DEFINED_SIGNALS[] = {
        SIGUSR1, SIGUSR2
    };
    constexpr std::size_t USER_DEFINED_SIGNALS_COUNT = std::size(USER_DEFINED_SIGNALS);

    // Critical Network Signal (must block globally)
    constexpr int CRITICAL_COREDUMP_SIGNAL = SIGPIPE;

    // Worker Thread Blocked Signals (prevent syscall interruption)
    constexpr int TIMER_SIGNALS[] = {
        SIGALRM, SIGVTALRM, SIGPROF  // Use timerfd instead
    };
    constexpr std::size_t TIMER_SIGNALS_COUNT = std::size(TIMER_SIGNALS);

    constexpr int LEGACY_IO_SIGNALS[] = {
        SIGIO  // Use epoll instead
    };
    constexpr std::size_t LEGACY_IO_SIGNALS_COUNT = std::size(LEGACY_IO_SIGNALS);

    // Child process signals (block unless using fork())
    constexpr int CHILD_PROCESS_SIGNALS[] = {
        SIGCHLD
    };
    constexpr std::size_t CHILD_PROCESS_SIGNALS_COUNT = std::size(CHILD_PROCESS_SIGNALS);

} // anonymous namespace

namespace runtime::socket
{
    int BuildWorkerThreadSignalMask(sigset_t* mask) noexcept
    {
        if (!mask)
        {
            return -1;
        }
        sigemptyset(mask);

        // Block termination signals (let main thread handle them)
        for (auto sig : TERMINATION_SIGNALS)
        {
            sigaddset(mask, sig);  // SIGINT, SIGTERM, SIGHUP
        }
        
        // Block SIGPIPE (prevent coredump on broken socket writes)
        sigaddset(mask, CRITICAL_COREDUMP_SIGNAL);
        
        // Block user-defined and timer signals
        for (auto sig : USER_DEFINED_SIGNALS)
        {
            sigaddset(mask, sig);
        }
        for (auto sig : TIMER_SIGNALS)
        {
            sigaddset(mask, sig);
        }
        for (auto sig : LEGACY_IO_SIGNALS)
        {
            sigaddset(mask, sig);
        }
        for (auto sig : CHILD_PROCESS_SIGNALS)
        {
            sigaddset(mask, sig);
        }
        
        return 0;
    }

    int BuildMainThreadSignalMask(sigset_t* mask) noexcept
    {
        if (!mask)
        {
            return -1;
        }
        sigemptyset(mask);

        for (auto sig : TERMINATION_SIGNALS)
        {
            sigaddset(mask, sig);
        }
        sigaddset(mask, SIGUSR1);
        return 0;
    }

    int BuildGlobalProcessSignalMask(sigset_t* mask) noexcept
    {
        if (!mask)
        {
            return -1;
        }
        sigemptyset(mask);
        sigaddset(mask, CRITICAL_COREDUMP_SIGNAL);
        return 0;
    }
} // namespace runtime::socket

namespace
{
    void runtimeSignalHandler(std::int32_t sig) noexcept
    {
        // Handle signals that trigger graceful exit
        if (SIGINT == sig || SIGTERM == sig || SIGHUP == sig)
        {
            if (runtime::AppManager* app = runtime::AppManager::Instance())
            {
                app->setAppExited();
            }
        }
    }

    // Prevent duplicate handler registration
    std::atomic<bool> g_bHandlerInstalled{false};
} // namespace

std::int32_t runtime::socket::InitSigHandler() noexcept
{
    if (bool expected = false; !g_bHandlerInstalled.compare_exchange_strong(expected, true))
    {
        return 0;
    }

    struct sigaction act{};
    sigemptyset(&act.sa_mask);
    act.sa_flags = 0;
    act.sa_handler = runtimeSignalHandler;

    // Install exit-triggering signal handlers. The handler only flips the exit flag
    // and wakes the retained app-management notifier path owned by AppManager.
    if (sigaction(SIGINT, &act, nullptr) < 0 ||
        sigaction(SIGTERM, &act, nullptr) < 0 ||
        sigaction(SIGHUP, &act, nullptr) < 0)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Failed to set up signal handlers for graceful exit");
        g_bHandlerInstalled.store(false);
        return -1;
    }

    // Ignore other signals
    act.sa_handler = SIG_IGN;

    for (auto sig : TIMER_SIGNALS)
    {
        sigaction(sig, &act, nullptr);
    }
    for (auto sig : LEGACY_IO_SIGNALS)
    {
        sigaction(sig, &act, nullptr);
    }
    sigaction(CRITICAL_COREDUMP_SIGNAL, &act, nullptr);
    sigaction(SIGUSR2, &act, nullptr); // Explicitly ignore USR2

    for (auto sig : CHILD_PROCESS_SIGNALS)
    {
        sigaction(sig, &act, nullptr);
    }

    return 0;
}
