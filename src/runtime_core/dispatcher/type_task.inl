// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

inline bool runtime::TaskBucketBase::isEmpty() const noexcept
{
    return m_taskVector.empty();
}