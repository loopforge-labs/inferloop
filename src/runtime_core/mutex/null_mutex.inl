// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

inline void runtime::RuntimeNullMutex::Acquire() noexcept
{
}

inline void runtime::RuntimeNullMutex::Release() noexcept
{
}

inline void runtime::RuntimeNullMutex::AcquireRead() noexcept
{
}

inline void runtime::RuntimeNullMutex::AcquireWrite() noexcept
{
}

inline void runtime::RuntimeNullMutex::ReleaseRead() noexcept
{
}

inline void runtime::RuntimeNullMutex::ReleaseWrite() noexcept
{
}