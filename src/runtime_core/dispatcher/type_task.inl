#pragma once

inline bool runtime::TaskBucketBase::isEmpty() const noexcept
{
    return m_taskVector.empty();
}