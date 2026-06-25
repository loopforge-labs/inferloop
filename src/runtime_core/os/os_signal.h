// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/export.h"

#include <csignal> // For sigset_t

namespace runtime::socket
{
    /**
     * @brief Initialize process signal handling for graceful shutdown.
     *
     * When to call:
     * - Call only from `main.inl` (standalone applications).
     * - Do NOT call when integrated via `sdk_comm_init.h` (the host application owns signal handling).
     *
     * Linux behavior:
     * - installs signal handlers and ignores selected signals (e.g., SIGPIPE).
     *
     * Signals:
     * - Graceful exit: SIGINT, SIGTERM, SIGHUP
     * - Ignored: SIGPIPE, SIGUSR2, SIGALRM, SIGIO, etc.
     *
     * Notes:
     * - Call after the application framework is initialized (avoid touching uninitialized state).
     * - Safe to call multiple times (idempotent).
     * - Threading: intended to be called from a single thread during startup (typically main).
     *
     * @return 0 on success, -1 on failure
     */
    [[nodiscard]] RUNTIME_CORE_EXPORT std::int32_t InitSigHandler() noexcept;

    /**
     * @brief Build signal mask for worker threads
     * Worker threads should block all async signals.
     * @param mask Output sigset_t to populate
     * @return 0 on success, -1 on error
     */
    [[nodiscard]] RUNTIME_CORE_EXPORT int BuildWorkerThreadSignalMask(sigset_t* mask) noexcept;

    /**
     * @brief Build signal mask for main thread signalfd
     * Main thread uses signalfd to gracefully handle termination signals.
     * @param mask Output sigset_t to populate
     * @return 0 on success, -1 on error
     */
    [[nodiscard]] RUNTIME_CORE_EXPORT int BuildMainThreadSignalMask(sigset_t* mask) noexcept;

    /**
     * @brief Build global process signal mask (inherited by all threads)
     * Critical: MUST include SIGPIPE to prevent network coredumps.
     * @param mask Output sigset_t to populate
     * @return 0 on success, -1 on error
     */
    [[nodiscard]] RUNTIME_CORE_EXPORT int BuildGlobalProcessSignalMask(sigset_t* mask) noexcept;

} // namespace runtime::socket
