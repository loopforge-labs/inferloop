// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

inline void runtime::ThreadMutex::Acquire() noexcept
{
    ::pthread_mutex_lock(&m_mutex);
}

inline void runtime::ThreadMutex::Release() noexcept
{
    ::pthread_mutex_unlock(&m_mutex);
}

inline void runtime::ThreadMutex::AcquireRead() noexcept
{
    Acquire();
}

inline void runtime::ThreadMutex::AcquireWrite() noexcept
{
    Acquire();
}

inline void runtime::ThreadMutex::ReleaseRead() noexcept
{
    Release();
}

inline void runtime::ThreadMutex::ReleaseWrite() noexcept
{
    Release();
}
