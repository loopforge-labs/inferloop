// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/export.h"
#include "runtime_core/os/os_def.h"

namespace runtime::socket
{
    enum class CloseMode
    {
        Graceful,
        Immediate
    };

    RUNTIME_CORE_EXPORT void CloseSocket(handle_type handle, CloseMode mode = CloseMode::Immediate) noexcept;
}
