#pragma once

namespace runtime
{
    class RuntimeNullMutex
    {
    public:
        using MUTEX_TYPE = RuntimeNullMutex;

        static void Acquire() noexcept;
        static void Release() noexcept;

        static void AcquireRead() noexcept;
        static void AcquireWrite() noexcept;
        static void ReleaseRead() noexcept;
        static void ReleaseWrite() noexcept;
    };
} // namespace runtime

#include "runtime_core/mutex/null_mutex.inl"
