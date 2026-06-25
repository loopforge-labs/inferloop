// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/project_assert.h"

#include "runtime_core/log.h"
#include "runtime_core/os/os_last_error.h"
#include "runtime_core/dispatcher/type_task.h"

runtime::TaskBucketBase::TaskBucketBase() = default;
runtime::TaskBucketBase::TaskBucketBase(const TaskBucketBase& other) = default;
runtime::TaskBucketBase::~TaskBucketBase() noexcept = default;
runtime::TaskBucketBase::TaskBucketBase(TaskBucketBase&& other) = default;

runtime::TaskBucketBase& runtime::TaskBucketBase::operator=(const TaskBucketBase& other) = default;
runtime::TaskBucketBase& runtime::TaskBucketBase::operator=(TaskBucketBase&& other) = default;

std::int32_t runtime::TaskBucketBase::InsertTask(TaskInterface* task) noexcept
{
    // Early validation: null pointer check
    if (RUNTIME_CORE_UNLIKELY(!task))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("InsertTask: null task pointer");
        return -1;
    }

    // Check for duplicate task
#if CPP_STANDARD >= 20
    if (const auto it = std::ranges::find(m_taskVector, task); RUNTIME_CORE_UNLIKELY(it != m_taskVector.end()))
    {
        // Task already exists in the list
        RUNTIME_CORE_RUN_WARNING_LOG("InsertTask: task already exists (Type:{}, ID:{})", 
                            task->getTaskType(), task->getTaskID());
        return -1;
    }
#else
    if (const auto it = std::find(m_taskVector.begin(), m_taskVector.end(), task); RUNTIME_CORE_UNLIKELY(it != m_taskVector.end()))
    {
        // Task already exists in the list
        RUNTIME_CORE_RUN_WARNING_LOG("InsertTask: task already exists (Type:{}, ID:{})", 
                            task->getTaskType(), task->getTaskID());
        return -1;
    }
#endif

    // Normal path: insert task
    try
    {
        m_taskVector.push_back(task);
    }
    catch (const std::bad_alloc& e)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("InsertTask: memory allocation failed - {}", e.what());
        return -1;
    }
    catch (...)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("InsertTask: unknown exception during insertion");
        return -1;
    }

    return 0;
}

std::int32_t runtime::TaskBucketBase::EraseTask(const std::uint16_t taskID) noexcept
{
    // Search for task by ID
#if CPP_STANDARD >= 20
    // C++20 ranges library
    if (const auto it = std::ranges::find_if(m_taskVector, [taskID](TaskInterface* task)
                                             { return task && task->getTaskID() == taskID; });
        RUNTIME_CORE_LIKELY(it != m_taskVector.end()))
    {
        m_taskVector.erase(it);
        return 0; // Successfully erased
    }
#else
    // C++17 and below
    if (const auto it = std::find_if(m_taskVector.begin(), m_taskVector.end(), [taskID](const TaskInterface* task)
                                     { return task && task->getTaskID() == taskID; });
        RUNTIME_CORE_LIKELY(it != m_taskVector.end()))
    {
        m_taskVector.erase(it);
        return 0; // Successfully erased
    }
#endif

    // Error path: task not found
    RUNTIME_CORE_RUN_WARNING_LOG("EraseTask: task ID {} not found in list", taskID);
    return -1;
}

std::int32_t runtime::TaskBucketBase::EraseTask(const TypeIdPair& pr) noexcept
{
    // Search for task by Type and ID pair
#if CPP_STANDARD >= 20
    // C++20 ranges library
    if (const auto it = std::ranges::find_if(m_taskVector, [pr](TaskInterface* task)
                                             { return task && task->getTaskType() == pr.m_type && task->getTaskID() == pr.m_id; });
        RUNTIME_CORE_LIKELY(it != m_taskVector.end()))
    {
        m_taskVector.erase(it);
        return 0; // Successfully erased
    }
#else
    // C++17 and below
    if (const auto it = std::find_if(m_taskVector.begin(), m_taskVector.end(), [pr](const TaskInterface* task)
                                     { return task && task->getTaskType() == pr.m_type && task->getTaskID() == pr.m_id; });
        RUNTIME_CORE_LIKELY(it != m_taskVector.end()))
    {
        m_taskVector.erase(it);
        return 0; // Successfully erased
    }
#endif

    // Error path: task not found
    RUNTIME_CORE_RUN_WARNING_LOG("EraseTask: task (Type:{}, ID:{}) not found in list", pr.m_type, pr.m_id);
    return -1;
}

void runtime::TaskBucketBase::getTaskList(std::vector<TaskInterface*>& rTaskList) const noexcept
{
    try
    {
        // Copy task list (may throw std::bad_alloc if out of memory)
        rTaskList = m_taskVector;
    }
    catch (const std::bad_alloc& e)
    {
        // Memory allocation failure during copy
        RUNTIME_CORE_RUN_ERROR_LOG("getTaskList: memory allocation failed - {}", e.what());
        rTaskList.clear(); // Ensure output is in a valid state
    }
    catch (const std::exception& e)
    {
        // Other standard exceptions
        RUNTIME_CORE_RUN_ERROR_LOG("getTaskList: exception during copy - {}", e.what());
        rTaskList.clear();
    }
    catch (...)
    {
        // Unknown exceptions (should be extremely rare)
        RUNTIME_CORE_RUN_ERROR_LOG("getTaskList: unknown exception during copy");
        rTaskList.clear();
    }
}

std::int32_t runtime::TaskBucketBase::broadcastMessage(Message* message) const noexcept
{
    // Early validation: null message check
    if (RUNTIME_CORE_UNLIKELY(!message))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("broadcastMessage: null message pointer");
        return -1;
    }

    // Early return: no tasks to broadcast to
    if (RUNTIME_CORE_UNLIKELY(m_taskVector.empty()))
    {
        deleteMessage(message);
        return 0; // Successfully broadcast to zero tasks
    }

    // Broadcast message to all tasks in the list
    const std::uint16_t msgType = message->getMsgType();
    
    for (auto* task : m_taskVector)
    {
        // Skip null task pointers (defensive programming)
        if (RUNTIME_CORE_UNLIKELY(!task))
        {
            RUNTIME_CORE_RUN_WARNING_LOG("broadcastMessage: null task pointer in list, msg type:{}", msgType);
            continue;
        }

        // Clone message for this task
        Message* tempMsg = cloneMessage(message);
        if (RUNTIME_CORE_UNLIKELY(!tempMsg))
        {
            // Message cloning failed - log error and continue to next task
            RUNTIME_CORE_RUN_ERROR_LOG("broadcastMessage: failed to clone message (Type:{}), target task:[{}-{}]", 
                              msgType, task->getTaskType(), task->getTaskID());
            continue;
        }

        // Post message to task
        if (RUNTIME_CORE_UNLIKELY(task->PostMsg(tempMsg) != 0))
        {
            // PostMsg failed - clean up cloned message
            RUNTIME_CORE_RUN_WARNING_LOG("broadcastMessage: PostMsg failed (MsgType:{}), target task:[{}-{}]", 
                                msgType, task->getTaskType(), task->getTaskID());
            deleteMessage(tempMsg);
        }
        // Success: message ownership transferred to task's queue
    }

    // Clean up original message after broadcasting
    deleteMessage(message);

    return 0; // Successfully broadcast
}

runtime::TaskBucket<runtime::ThreadMutex>::TaskBucket(const TaskBucket& typeTask) noexcept
    : TaskBucketBase(typeTask)
{
    // Copy atomic index from source with relaxed ordering (copy constructor doesn't need synchronization)
    m_index.store(typeTask.m_index.load(std::memory_order_relaxed), std::memory_order_relaxed);
}

runtime::TaskBucket<runtime::ThreadMutex>::TaskBucket(TaskBucket&& typeTask) noexcept
    : TaskBucketBase(std::move(typeTask))
{
    m_index.store(0, std::memory_order_relaxed);
}

runtime::TaskBucket<runtime::ThreadMutex>& runtime::TaskBucket<runtime::ThreadMutex>::operator=(const TaskBucket& typeTask) noexcept
{
    if (this != &typeTask)
    {
        TaskBucketBase::operator=(typeTask);
        m_index.store(typeTask.m_index.load());
    }

    return *this;
}

runtime::TaskBucket<runtime::ThreadMutex>& runtime::TaskBucket<runtime::ThreadMutex>::operator=(TaskBucket&& typeTask) noexcept
{
    if (this != &typeTask)
    {
        TaskBucketBase::operator=(std::move(typeTask));
        m_index.store(typeTask.m_index.load());
    }

    return *this;
}

runtime::TaskInterface* runtime::TaskBucket<runtime::ThreadMutex>::getTask() noexcept
{
    // Defensive check: task list should never be empty when getTask is called
    RUNTIME_CORE_ASSERT(!m_taskVector.empty());
    if (RUNTIME_CORE_UNLIKELY(m_taskVector.empty()))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("getTask: task list is empty");
        return nullptr;
    }

    // Round-robin task selection with atomic index (thread-safe)
    // Uses relaxed ordering for performance - index overflow is handled by modulo
    const std::uint16_t currentIndex = m_index.fetch_add(1, std::memory_order_relaxed);
    return m_taskVector[currentIndex % m_taskVector.size()];
}

// TaskBucket<RwThreadMutex> implementation
runtime::TaskBucket<runtime::RwThreadMutex>::TaskBucket(const TaskBucket& typeTask) noexcept
    : TaskBucketBase(typeTask)
{
    m_index.store(typeTask.m_index.load(std::memory_order_relaxed), std::memory_order_relaxed);
}

runtime::TaskBucket<runtime::RwThreadMutex>::TaskBucket(TaskBucket&& typeTask) noexcept
    : TaskBucketBase(std::move(typeTask))
{
    m_index.store(0, std::memory_order_relaxed);
}

runtime::TaskBucket<runtime::RwThreadMutex>& runtime::TaskBucket<runtime::RwThreadMutex>::operator=(const TaskBucket& typeTask) noexcept
{
    if (this != &typeTask)
    {
        TaskBucketBase::operator=(typeTask);
        m_index.store(typeTask.m_index.load());
    }
    return *this;
}

runtime::TaskBucket<runtime::RwThreadMutex>& runtime::TaskBucket<runtime::RwThreadMutex>::operator=(TaskBucket&& typeTask) noexcept
{
    if (this != &typeTask)
    {
        TaskBucketBase::operator=(std::move(typeTask));
        m_index.store(typeTask.m_index.load());
    }
    return *this;
}

runtime::TaskInterface* runtime::TaskBucket<runtime::RwThreadMutex>::getTask() noexcept
{
    // Defensive check: task list should never be empty when getTask is called
    RUNTIME_CORE_ASSERT(!m_taskVector.empty());
    if (RUNTIME_CORE_UNLIKELY(m_taskVector.empty()))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("getTask: task list is empty");
        return nullptr;
    }

    // Round-robin task selection with atomic index (thread-safe)
    // Uses relaxed ordering for performance - index overflow is handled by modulo
    const std::uint16_t currentIndex = m_index.fetch_add(1, std::memory_order_relaxed);
    return m_taskVector[currentIndex % m_taskVector.size()];
}

// TaskBucket<RuntimeNullMutex> implementation
runtime::TaskBucket<runtime::RuntimeNullMutex>::TaskBucket(const TaskBucket& typeTask) noexcept
    : TaskBucketBase(typeTask)
    , m_index(typeTask.m_index)
{
}

runtime::TaskBucket<runtime::RuntimeNullMutex>::TaskBucket(TaskBucket&& typeTask) noexcept
    : TaskBucketBase(std::move(typeTask))
    , m_index(typeTask.m_index)
{
}

runtime::TaskBucket<runtime::RuntimeNullMutex>& runtime::TaskBucket<runtime::RuntimeNullMutex>::operator=(const TaskBucket& typeTask) noexcept
{
    if (this != &typeTask)
    {
        TaskBucketBase::operator=(typeTask);
        m_index = typeTask.m_index;
    }
    return *this;
}

runtime::TaskBucket<runtime::RuntimeNullMutex>& runtime::TaskBucket<runtime::RuntimeNullMutex>::operator=(TaskBucket&& typeTask) noexcept
{
    if (this != &typeTask)
    {
        TaskBucketBase::operator=(std::move(typeTask));
        m_index = typeTask.m_index;
    }
    return *this;
}

runtime::TaskInterface* runtime::TaskBucket<runtime::RuntimeNullMutex>::getTask() noexcept
{
    // Defensive check: task list should never be empty when getTask is called
    RUNTIME_CORE_ASSERT(!m_taskVector.empty());
    if (RUNTIME_CORE_UNLIKELY(m_taskVector.empty()))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("getTask: task list is empty");
        return nullptr;
    }

    // Round-robin task selection with non-atomic index (single-threaded)
    // Note: RuntimeNullMutex variant assumes single-threaded access, no atomic needed
    if (RUNTIME_CORE_LIKELY(m_index < m_taskVector.size()))
    {
        return m_taskVector[m_index++];
    }

    // Wrap around when index reaches end
    m_index = 0;
    return m_taskVector[0];
}