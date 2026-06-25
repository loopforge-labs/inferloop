// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

inline std::int32_t runtime::EpollReactor::RegisterPipeHandler(ReactorHandlerPtr serviceHandler) noexcept
{
    return this->RegisterHandler(serviceHandler, runtime::socket::kReadMask);
}
