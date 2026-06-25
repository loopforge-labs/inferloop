// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/export.h"

#include "runtime_core/os/os_def.h"

namespace runtime::socket
{
    // Creates a periodic timerfd handle.
    [[nodiscard]] RUNTIME_CORE_EXPORT runtime::socket::handle_type CreateTimerHandle(const std::uint32_t precisionMillis) noexcept;

    // Closes a timerfd handle if it is valid.
    RUNTIME_CORE_EXPORT void CloseTimerHandle(runtime::socket::handle_type h) noexcept;
} // namespace runtime::socket
