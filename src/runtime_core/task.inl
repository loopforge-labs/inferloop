// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/project_assert.h"

inline bool runtime::Task::isKeepRunning() const noexcept
{
    return m_keepRunning;
}

inline void* runtime::Task::Malloc(std::size_t size) noexcept
{
    return std::malloc(size);
}

inline void runtime::Task::Free(void* p, [[maybe_unused]] const std::size_t size) noexcept
{
    std::free(p);
}

template <typename T, typename... Args>
inline T* runtime::Task::Allocate(Args&&... args) noexcept
{
    return new (std::nothrow) T(std::forward<Args>(args)...);
}

template <typename T>
inline void runtime::Task::Deallocate(T* p) noexcept
{
    delete p;
}
