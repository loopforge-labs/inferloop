// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <pthread.h>
#include <unistd.h>

#include "runtime_core/os/os_thread.h"

runtime::socket::thread_type runtime::socket::ThreadSelf() noexcept
{
    return ::pthread_self();
}

std::int32_t runtime::socket::ProcessId() noexcept
{
    return ::getpid();
}

void runtime::socket::PthreadExit() noexcept
{
    return ::pthread_exit(nullptr);
}
