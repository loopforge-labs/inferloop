#pragma once

template <typename RUNTIME_CORE_MUTEX_TYPE>
runtime::MutexGuard<RUNTIME_CORE_MUTEX_TYPE>::MutexGuard(RUNTIME_CORE_MUTEX_TYPE& mutex) noexcept
    : m_mutex(mutex)
{
    mutex.Acquire();
}

template <typename RUNTIME_CORE_MUTEX_TYPE>
runtime::MutexGuard<RUNTIME_CORE_MUTEX_TYPE>::~MutexGuard() noexcept
{
    m_mutex.Release();
}