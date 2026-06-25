#include "runtime_core/mutex/thread_mutex.h"

runtime::ThreadMutex::ThreadMutex() noexcept
{
    ::pthread_mutex_init(&m_mutex, nullptr);
}

runtime::ThreadMutex::~ThreadMutex() noexcept
{
    ::pthread_mutex_destroy(&m_mutex);
}
