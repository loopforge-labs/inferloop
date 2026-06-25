// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/mutex/thread_mutex.h"

runtime::ThreadMutex::ThreadMutex() noexcept
{
    ::pthread_mutex_init(&m_mutex, nullptr);
}

runtime::ThreadMutex::~ThreadMutex() noexcept
{
    ::pthread_mutex_destroy(&m_mutex);
}
