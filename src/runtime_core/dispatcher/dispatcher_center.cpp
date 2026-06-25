// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/dispatcher/dispatcher_center.h"

#include <exception>
#include <unordered_set>

#include "runtime_core/project_assert.h"

#include "runtime_core/log.h"

runtime::DispatcherCenter::DispatcherCenter() noexcept
{
    m_idTaskMap.max_load_factor(0.7f);
    m_typeTaskMap.max_load_factor(0.7f);
    m_msgTypeListMap.max_load_factor(0.7f);
    m_pendingDestroyTaskMap.max_load_factor(0.7f);
    m_idTaskMap.reserve(256);
    m_typeTaskMap.reserve(64);
    m_msgTypeListMap.reserve(64);
    m_pendingDestroyTaskMap.reserve(64);
}

std::int32_t runtime::DispatcherCenter::SendMsgByTypeID(Message* msg,
                                                        const std::uint16_t taskType,
                                                        const std::uint16_t taskID) noexcept
{
    AcquireRead();
    const auto it = m_idTaskMap.find(MakeKey(taskType, taskID));
    if (RUNTIME_CORE_UNLIKELY(it == m_idTaskMap.end()))
    {
        ReleaseRead();
        return -1;
    }

    const std::int32_t rc = it->second->PostMsg(msg);
    ReleaseRead();
    return rc;
}

std::int32_t runtime::DispatcherCenter::SendMsgByType(Message* msg, const std::uint16_t taskType) noexcept
{
    AcquireRead();
    const auto it = m_typeTaskMap.find(taskType);
    if (RUNTIME_CORE_UNLIKELY(it == m_typeTaskMap.end()))
    {
        ReleaseRead();
        return -1;
    }

    const std::int32_t rc = it->second.getTask()->PostMsg(msg);
    ReleaseRead();
    return rc;
}

runtime::TaskInterface* runtime::DispatcherCenter::getTask(const std::uint16_t taskType,
                                                           const std::uint16_t taskID) noexcept
{
    TaskInterface* task = nullptr;
    AcquireRead();
    if (const auto it = m_idTaskMap.find(MakeKey(taskType, taskID)); it != m_idTaskMap.end())
    {
        task = it->second;
    }
    ReleaseRead();
    return task;
}

void runtime::DispatcherCenter::getTaskListByType(std::vector<TaskInterface*>& rTaskList,
                                                  const std::uint16_t taskType) noexcept
{
    rTaskList.clear();
    AcquireRead();
    if (const auto it = m_typeTaskMap.find(taskType); it != m_typeTaskMap.end())
    {
        it->second.getTaskList(rTaskList);
    }
    ReleaseRead();
}

void runtime::DispatcherCenter::getTaskList(std::list<TaskInterface*>& taskLst) noexcept
{
    AcquireRead();
    getTaskListImpl(taskLst);
    ReleaseRead();
}

void runtime::DispatcherCenter::getTaskListImpl(std::list<TaskInterface*>& taskLst) noexcept
{
    for (const auto& [key, task] : m_idTaskMap)
    {
        taskLst.push_back(task);
    }
}

void runtime::DispatcherCenter::AcquireWrite() noexcept
{
    m_TaskMutex.AcquireWrite();
}

void runtime::DispatcherCenter::AcquireRead() noexcept
{
    m_TaskMutex.AcquireRead();
}

void runtime::DispatcherCenter::ReleaseRead() noexcept
{
    m_TaskMutex.ReleaseRead();
}

void runtime::DispatcherCenter::ReleaseWrite() noexcept
{
    m_TaskMutex.ReleaseWrite();
}

void runtime::DispatcherCenter::Clear() noexcept
{
    AcquireWrite();
    ClearImpl();
    ReleaseWrite();
}

void runtime::DispatcherCenter::ClearImpl() noexcept
{
    m_typeTaskMap.clear();
    m_idTaskMap.clear();
}

runtime::TypeIdPair runtime::DispatcherCenter::MakeKey(const std::uint16_t taskType,
                                                       const std::uint16_t taskID) noexcept
{
    return TypeIdPair(taskType, taskID);
}

std::int32_t runtime::DispatcherCenter::registerTaskImpl(TaskInterface* task,
                                                         const std::uint16_t taskType,
                                                         const std::uint16_t taskID) noexcept
{
    RUNTIME_CORE_ASSERT(kInvalidType != taskType);
    RUNTIME_CORE_ASSERT(task != nullptr);

    std::uint16_t assignedTaskID = taskID;
    if (assignedTaskID == kInvalidId)
    {
        assignedTaskID = AllocatedTypeID();
    }

    task->setTaskType(taskType);
    task->setTaskID(assignedTaskID);
    return registerTaskImpl(task);
}

std::int32_t runtime::DispatcherCenter::registerTaskImpl(TaskInterface* task) noexcept
{
    RUNTIME_CORE_ASSERT(task != nullptr);

    const std::uint16_t taskType = task->getTaskType();
    const std::uint16_t taskID = task->getTaskID();
    const auto key = MakeKey(taskType, taskID);

    try
    {
        const auto [idIt, inserted] = m_idTaskMap.emplace(key, task);
        (void)idIt;
        if (!inserted)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to register task: type={}, id={} already exists", taskType, taskID);
            return -1;
        }
    }
    catch (const std::exception& e)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Exception during task registration: {}", e.what());
        return -1;
    }

    type_task_type* typeTask = nullptr;
    try
    {
        auto it = m_typeTaskMap.find(taskType);
        if (it == m_typeTaskMap.end())
        {
            const auto [newIt, inserted] = m_typeTaskMap.emplace(taskType, type_task_type{});
            if (!inserted)
            {
                m_idTaskMap.erase(key);
                RUNTIME_CORE_RUN_ERROR_LOG("Failed to create task bucket for type={}", taskType);
                return -1;
            }
            typeTask = &newIt->second;
        }
        else
        {
            typeTask = &it->second;
        }
    }
    catch (const std::exception& e)
    {
        m_idTaskMap.erase(key);
        RUNTIME_CORE_RUN_ERROR_LOG("Exception during task bucket lookup: {}", e.what());
        return -1;
    }

    try
    {
        if (typeTask->InsertTask(task) != 0)
        {
            m_idTaskMap.erase(key);
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to insert task into bucket: type={}, id={}", taskType, taskID);
            return -1;
        }
    }
    catch (const std::exception& e)
    {
        m_idTaskMap.erase(key);
        RUNTIME_CORE_RUN_ERROR_LOG("Exception during bucket insertion: {}", e.what());
        return -1;
    }

    return 0;
}

runtime::TaskInterface* runtime::DispatcherCenter::unregisterTaskImpl(const std::uint16_t taskType,
                                                                      const std::uint16_t taskID) noexcept
{
    const auto key = MakeKey(taskType, taskID);
    const auto idIt = m_idTaskMap.find(key);
    if (idIt == m_idTaskMap.end())
    {
        return nullptr;
    }

    TaskInterface* task = idIt->second;
    if (const auto typeIt = m_typeTaskMap.find(taskType); typeIt != m_typeTaskMap.end())
    {
        type_task_type& typeTask = typeIt->second;
        if (typeTask.EraseTask(taskID) == 0 && typeTask.isEmpty())
        {
            m_typeTaskMap.erase(typeIt);
        }
    }

    m_idTaskMap.erase(idIt);
    return task;
}

std::int32_t runtime::DispatcherCenter::eraseTask(const std::uint16_t taskType,
                                                  const std::uint16_t taskID) noexcept
{
    return unregisterTaskImpl(taskType, taskID) != nullptr ? 0 : -1;
}

std::uint16_t runtime::DispatcherCenter::AllocatedTypeID() noexcept
{
    ++m_allocatedTypeIDSeq;
    if (m_allocatedTypeIDSeq == 0 || m_allocatedTypeIDSeq == kInvalidId)
    {
        m_allocatedTypeIDSeq = 1;
    }
    return m_allocatedTypeIDSeq;
}

std::int32_t runtime::DispatcherCenter::Exit(std::list<TaskInterface*>& destroyTaskLst) noexcept
{
    std::list<TaskInterface*> activeTaskLst;   // Active tasks
    std::list<TaskInterface*> pendingTaskLst;  // Pending destroy tasks
    std::unordered_set<TaskInterface*> destroyTaskSet; // Use set to deduplicate

    AcquireWrite();

    // 1. Get all active tasks
    this->getTaskListImpl(activeTaskLst);

    // 2. Move pending destroy tasks to local list (keep dispatcher maps intact for message delivery)
    for (const auto& it : m_pendingDestroyTaskMap)
    {
        pendingTaskLst.push_back(it.second);
    }
    m_pendingDestroyTaskMap.clear();
    ClearImpl();

    ReleaseWrite();

    // Step 3: Deduplicate tasks (merge active and pending into one set)
    for (auto task : activeTaskLst)
    {
        destroyTaskSet.insert(task);
    }

    for (auto task : pendingTaskLst)
    {
        destroyTaskSet.insert(task);
    }

    // Step 4: Filter Task instances by calling Exit(EN_STOP_TASK)
    // Only Task returns EN_RES_TASK_TYPE (Service returns EN_RES_SERVICE_TYPE and is filtered out)
    for (auto task : destroyTaskSet)
    {
        if (runtime::RES_TYPE::kTaskType == task->Exit(EXIT_TASK_PARAM::kStopTask))
        {
            destroyTaskLst.push_back(task);
        }
    }

    // Step 5: Call Exit(kExitTask) for filtered Task instances
    for (auto task : destroyTaskLst)
    {
        if (RUNTIME_CORE_UNLIKELY(runtime::RES_TYPE::kTaskType != task->Exit(EXIT_TASK_PARAM::kExitTask)))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Task Exit(kExitTask) returned unexpected result, type:{}, id:{}",
                              task->getTaskType(), task->getTaskID());
        }
    }

    return 0;
}

std::int32_t runtime::DispatcherCenter::RegisterTask(TaskInterface* task, const std::uint16_t taskType, const std::uint16_t taskID, const bool notify) noexcept
{
    RUNTIME_CORE_ASSERT(kInvalidType != taskType);
    RUNTIME_CORE_ASSERT(task);

    AcquireWrite();

    // Remove from pending destroy map if re-registering
    const auto key = MakeKey(taskType, taskID);
    if (const auto it = m_pendingDestroyTaskMap.find(key); it != m_pendingDestroyTaskMap.end())
    {
        m_pendingDestroyTaskMap.erase(it);
        RUNTIME_CORE_RUN_INFO_LOG("Task restored from pending destroy: type={}, id={}", taskType, taskID);
    }

    const auto res = this->registerTaskImpl(task, taskType, taskID);

    if (res)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("type:{} id:{} repeat.", taskType, taskID);
    }

    ReleaseWrite();

    if (res == 0 && notify)
    {
        if (task->Init())
        {
            AcquireWrite();
            this->unregisterTaskImpl(task->getTaskType(), task->getTaskID());
            // Note: Don't add to pending map here, Init() failure should discard the task
            ReleaseWrite();
            RUNTIME_CORE_RUN_WARNING_LOG("call task Init() failed.");

            return -1;
        }
    }

    return res;
}

runtime::TaskInterface* runtime::DispatcherCenter::UnregisterTask(const std::uint16_t taskType, const std::uint16_t taskID, const bool notify) noexcept
{
    AcquireWrite();
    TaskInterface* task = this->unregisterTaskImpl(taskType, taskID);
    
    if (task)
    {
        if (notify)
        {
            // Immediate destroy: call Exit() and don't add to pending map
            ReleaseWrite();
            task->Exit(EXIT_TASK_PARAM::kExitTask);
        }
        else
        {
            // Delayed destroy: add to pending destroy map
            const auto key = MakeKey(taskType, taskID);
            m_pendingDestroyTaskMap[key] = task;
            
            ReleaseWrite();
            
            RUNTIME_CORE_RUN_INFO_LOG("Task moved to pending destroy: type={}, id={}", taskType, taskID);
        }
    }
    else
    {
        ReleaseWrite();
    }

    return task;
}

runtime::TaskInterface* runtime::DispatcherCenter::UnregisterTaskImmediate(const std::uint16_t taskType, const std::uint16_t taskID) noexcept
{
    AcquireWrite();
    
    // Try to remove from active map
    TaskInterface* task = this->unregisterTaskImpl(taskType, taskID);
    
    // Also remove from pending destroy map
    const auto key = MakeKey(taskType, taskID);
    if (const auto it = m_pendingDestroyTaskMap.find(key); it != m_pendingDestroyTaskMap.end())
    {
        if (!task)
        {
            task = it->second; // If not found in active map, get from pending map
        }
        m_pendingDestroyTaskMap.erase(it);
    }
    
    ReleaseWrite();
    
    if (task)
    {
        RUNTIME_CORE_RUN_INFO_LOG("Task immediately unregistered: type={}, id={}", taskType, taskID);
    }
    
    return task;
}

std::int32_t runtime::DispatcherCenter::SubscribeMsgTypeListImpl(const std::list<std::uint16_t>& msgTypeList, const std::uint16_t nodeType, const std::uint16_t taskType) noexcept
{
    const TypeIdPair pr(nodeType, taskType);
    std::int32_t changeCount = 0;

    if (const auto it = m_msgTypeListMap.find(pr); it == m_msgTypeListMap.end())
    {
        try
        {
            SMsgTypeList lst{std::list<std::uint16_t>(msgTypeList.begin(), msgTypeList.end()), 1};
            m_msgTypeListMap.emplace(pr, std::move(lst));
            ++changeCount;
        }
        catch (const std::exception& e)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to subscribe message type list: node type={}, task type={}, error={}",
                              nodeType, taskType, e.what());
        }
        catch (...)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to subscribe message type list: node type={}, task type={}, unknown error",
                              nodeType, taskType);
        }
    }
    else
    {
        ++it->second.m_refCount;
    }

    return changeCount;
}

void runtime::DispatcherCenter::broadcastMessageDispatcherInfoChange(const TaskInterface* subscriber) noexcept
{
    DispatchInfoChangedNotification notify;

    AcquireRead();

    for (const auto& [key, task] : m_idTaskMap)
    {
        if (subscriber != task)
        {
            if (RUNTIME_CORE_UNLIKELY(task->PostTaskMsg(notify) != 0))
            {
                RUNTIME_CORE_RUN_WARNING_LOG("PostTaskMsg dispatcher info change failed: type={}, id={}", task->getTaskType(), task->getTaskID());
            }
        }
    }

    ReleaseRead();
}

void runtime::DispatcherCenter::SubscribeMsgTypeList(const std::list<std::uint16_t>& msgTypeList, const std::uint16_t nodeType, const std::uint16_t taskType, const TaskInterface* subscriber) noexcept
{
    std::int32_t changeCount = 0;

    this->AcquireWrite();
    changeCount += this->SubscribeMsgTypeListImpl(msgTypeList, nodeType, taskType);
    this->ReleaseWrite();

    if (changeCount)
    {
        this->broadcastMessageDispatcherInfoChange(subscriber);
    }
}

void runtime::DispatcherCenter::SubscribeMsgTypeList(const std::list<ForwardDispatchInfoChangeItem>& lstItem, const std::uint16_t nodeType, const TaskInterface* subscriber) noexcept
{
    std::int32_t changeCount = 0;

    this->AcquireWrite();

    for (const auto& [taskType, msgTypeList] : lstItem)
    {
        changeCount += this->SubscribeMsgTypeListImpl(msgTypeList, nodeType, taskType);
    }
    this->ReleaseWrite();

    if (changeCount)
    {
        this->broadcastMessageDispatcherInfoChange(subscriber);
    }
}

void runtime::DispatcherCenter::UnSubscribeMsgTypeList(const std::uint16_t nodeType, const std::uint16_t taskType, const TaskInterface* subscriber) noexcept
{
    RUNTIME_CORE_RUN_INFO_LOG("UnSubscribeMsgTypeList, node type:{}, task type:{}", nodeType, taskType);

    const TypeIdPair pr(nodeType, taskType);
    bool shouldBroadcast = false;

    this->AcquireWrite();
    if (const auto it = m_msgTypeListMap.find(pr); it != m_msgTypeListMap.end())
    {
        SMsgTypeList& lst = it->second;

        if (lst.m_refCount == 1)
        {
            m_msgTypeListMap.erase(it);
            shouldBroadcast = true;
        }
        else
        {
            --lst.m_refCount;
        }
    }
    this->ReleaseWrite();

    if (shouldBroadcast)
    {
        this->broadcastMessageDispatcherInfoChange(subscriber);
    }
}

void runtime::DispatcherCenter::UnSubscribeMsgTypeList(const std::uint16_t nodeType, const TaskInterface* subscriber) noexcept
{
    RUNTIME_CORE_RUN_INFO_LOG("UnSubscribeMsgTypeList, node type:{}, sub task type:{}", nodeType, subscriber->getTaskType());

    bool needBroadcastDispatcherInfoChangeNotify = false;

    this->AcquireWrite();

    for (auto it = m_msgTypeListMap.begin(); it != m_msgTypeListMap.end();)
    {
        if (it->first.getType() == nodeType)
        {
            SMsgTypeList& lst = it->second;

            if (lst.m_refCount == 1)
            {
                it = m_msgTypeListMap.erase(it);
                needBroadcastDispatcherInfoChangeNotify = true;
            }
            else
            {
                --lst.m_refCount;
                ++it;
            }
        }
        else
        {
            ++it;
        }
    }

    this->ReleaseWrite();

    if (needBroadcastDispatcherInfoChangeNotify)
    {
        this->broadcastMessageDispatcherInfoChange(subscriber);
    }
}


void runtime::DispatcherCenter::getNodeTaskPairMsgTypeList(std::list<SNodeTaskPairMsgTypeList>& lst) noexcept
{
    this->AcquireRead();

    for (const auto& [key, msgList] : m_msgTypeListMap)
    {
        lst.push_back({key, msgList.m_msgTypeList});
    }

    this->ReleaseRead();
}

runtime::DispatcherCenter& runtime::DispatcherCenter::Instance() noexcept
{
    static DispatcherCenter dispatcherCenter;
    return dispatcherCenter;
}

void runtime::DispatcherCenter::Destroy(const std::list<TaskInterface*>& destroyTaskLst) const noexcept
{
    for (auto* task : destroyTaskLst)
    {
        delete task;
    }
}
