#include "runtime_core/log.h"

#include "runtime_core/mutex/rw_thread_mutex.h"

runtime::RwThreadMutex::RwThreadMutex() noexcept
{
    int result = pthread_rwlock_init(&m_rwMutex, nullptr);
    if (result != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("pthread_rwlock_init failed: {}", result);
    }
}

runtime::RwThreadMutex::~RwThreadMutex() noexcept
{
    pthread_rwlock_destroy(&m_rwMutex);
}
