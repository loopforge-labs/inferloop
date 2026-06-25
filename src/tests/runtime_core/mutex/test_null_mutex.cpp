// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <gtest/gtest.h>

#include "runtime_core/mutex/guard.h"
#include "runtime_core/mutex/null_mutex.h"

TEST(NullMutexTest, OperationsAreNoOps)
{
    runtime::RuntimeNullMutex mutex;

    mutex.Acquire();
    mutex.Release();
    mutex.AcquireRead();
    mutex.ReleaseRead();
    mutex.AcquireWrite();
    mutex.ReleaseWrite();

    runtime::MutexGuard<runtime::RuntimeNullMutex> guard(mutex);
    SUCCEED();
}
