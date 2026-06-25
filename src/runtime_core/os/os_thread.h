// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstdint>
#include <pthread.h>

#include "runtime_core/export.h"

namespace runtime::socket
{
    using thread_type = pthread_t;

    // Returns the current thread identifier.
    [[nodiscard]] RUNTIME_CORE_EXPORT thread_type ThreadSelf() noexcept;

    // Returns the current process identifier.
    [[nodiscard]] RUNTIME_CORE_EXPORT std::int32_t ProcessId() noexcept;

    // Exits the current worker thread.
    RUNTIME_CORE_EXPORT void PthreadExit() noexcept;
} // namespace runtime::socket
