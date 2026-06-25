// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#if defined(_LINUX_PLATFORM_) || defined(_ANDROID_PLATFORM_) || defined(_ARM_LINUX_PLATFORM_)
#include "runtime_core/reactor/message_reactor.h"
#include "runtime_core/reactor/epoll_reactor.h"
#include "runtime_core/reactor/timer_reactor.h"
namespace runtime
{
    /// @brief Retained Linux service reactor stack: timer + message + epoll.
    using ServiceReactor = TimerReactor<MessageReactor<EpollReactor>>;
} // namespace runtime
#else
#error "Only Linux/Android ARM reactor implementations are retained in this trimmed tree."
#endif
