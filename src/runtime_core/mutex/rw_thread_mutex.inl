// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

inline void runtime::RwThreadMutex::AcquireRead() noexcept
{
    pthread_rwlock_rdlock(&m_rwMutex);
}

inline void runtime::RwThreadMutex::AcquireWrite() noexcept
{
    pthread_rwlock_wrlock(&m_rwMutex);
}

inline void runtime::RwThreadMutex::ReleaseRead() noexcept
{
    pthread_rwlock_unlock(&m_rwMutex);
}

inline void runtime::RwThreadMutex::ReleaseWrite() noexcept
{
    pthread_rwlock_unlock(&m_rwMutex);
}
