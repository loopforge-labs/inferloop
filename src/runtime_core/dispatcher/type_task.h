// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <atomic>
#include <vector>

#include "runtime_core/export.h"

#include "runtime_core/mutex/null_mutex.h"
#include "runtime_core/mutex/thread_mutex.h"
#include "runtime_core/mutex/rw_thread_mutex.h"
#include "runtime_core/type_id_pair.h"
#include "runtime_core/task_interface.h"

namespace runtime
{
    class RUNTIME_CORE_EXPORT TaskBucketBase
    {
    public:
        using TaskPtr = TaskInterface*;

        TaskBucketBase();
        virtual ~TaskBucketBase() noexcept;
        TaskBucketBase(const TaskBucketBase& other);
        TaskBucketBase(TaskBucketBase&& other);

        TaskBucketBase& operator=(const TaskBucketBase& other);
        TaskBucketBase& operator=(TaskBucketBase&& other);

        [[nodiscard]] std::int32_t InsertTask(TaskInterface* task) noexcept;
        [[nodiscard]] std::int32_t EraseTask(std::uint16_t taskID) noexcept;
        [[nodiscard]] std::int32_t EraseTask(const TypeIdPair& pr) noexcept;
        void getTaskList(std::vector<TaskInterface*>& rTaskList) const noexcept;
        [[nodiscard]] bool isEmpty() const noexcept;

        std::int32_t broadcastMessage(Message* message) const noexcept;

    protected:
        std::vector<TaskInterface*> m_taskVector;
    };

    template <typename TASK_MUTEX_TYPE>
    class TaskBucket;

    template <>
    class RUNTIME_CORE_EXPORT TaskBucket<ThreadMutex> final : public TaskBucketBase
    {
    public:
        TaskBucket() = default;
        TaskBucket(const TaskBucket& typeTask) noexcept;
        TaskBucket(TaskBucket&& typeTask) noexcept;

        TaskBucket& operator=(const TaskBucket& typeTask) noexcept;
        TaskBucket& operator=(TaskBucket&& typeTask) noexcept;

        TaskInterface* getTask() noexcept;

    private:
        std::atomic<std::uint16_t> m_index{0};
    };

    template <>
    class RUNTIME_CORE_EXPORT TaskBucket<RwThreadMutex> final : public TaskBucketBase
    {
    public:
        TaskBucket() = default;
        TaskBucket(const TaskBucket& typeTask) noexcept;
        TaskBucket(TaskBucket&& typeTask) noexcept;

        TaskBucket& operator=(const TaskBucket& typeTask) noexcept;
        TaskBucket& operator=(TaskBucket&& typeTask) noexcept;

        TaskInterface* getTask() noexcept;

    private:
        std::atomic<std::uint16_t> m_index{0};
    };

    template <>
    class RUNTIME_CORE_EXPORT TaskBucket<RuntimeNullMutex> final : public TaskBucketBase
    {
    public:
        TaskBucket() = default;
        TaskBucket(const TaskBucket& typeTask) noexcept;
        TaskBucket(TaskBucket&& typeTask) noexcept;

        TaskBucket& operator=(const TaskBucket& typeTask) noexcept;
        TaskBucket& operator=(TaskBucket&& typeTask) noexcept;

        TaskInterface* getTask() noexcept;

    private:
        std::uint16_t m_index = 0;
    };
} // namespace runtime
#include "runtime_core/dispatcher/type_task.inl"
