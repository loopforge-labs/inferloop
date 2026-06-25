// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstdint>
#include <list>
#include <unordered_map>
#include <vector>

#include "runtime_core/comm_def.h"
#include "runtime_core/dispatcher/type_task.h"
#include "runtime_core/export.h"
#include "runtime_core/log.h"
#include "runtime_core/mutex/rw_thread_mutex.h"
#include "runtime_core/system_messages.h"
#include "runtime_core/type_id_pair.h"

namespace runtime
{
    struct SNodeTaskPairMsgTypeList
    {
        TypeIdPair m_nodeTaskPair;
        std::list<std::uint16_t> m_msgTypeList;
    };

    class RUNTIME_CORE_EXPORT DispatcherCenter
    {
        struct SMsgTypeList
        {
            std::list<std::uint16_t> m_msgTypeList;
            std::uint32_t m_refCount = 0;
        };

        using type_task_type = TaskBucket<RwThreadMutex>;
        using type_id_task_map_type = std::unordered_map<TypeIdPair, TaskInterface*>;
        using type_task_map_type = std::unordered_map<std::uint16_t, type_task_type>;
        using nodetask2msgtypes = std::unordered_map<TypeIdPair, SMsgTypeList>;

    public:
        static DispatcherCenter& Instance() noexcept;

        std::int32_t Exit(std::list<TaskInterface*>& destroyTaskLst) noexcept;
        void Destroy(const std::list<TaskInterface*>& destroyTaskLst) const noexcept;

        std::int32_t RegisterTask(TaskInterface* task,
                                  std::uint16_t taskType,
                                  std::uint16_t taskID = kInvalidId,
                                  bool notify = true) noexcept;
        TaskInterface* UnregisterTask(std::uint16_t taskType, std::uint16_t taskID, bool notify = true) noexcept;
        TaskInterface* UnregisterTaskImmediate(std::uint16_t taskType, std::uint16_t taskID) noexcept;

        void SubscribeMsgTypeList(const std::list<ForwardDispatchInfoChangeItem>& lstItem,
                                  std::uint16_t nodeType,
                                  const TaskInterface* subscriber) noexcept;
        void SubscribeMsgTypeList(const std::list<std::uint16_t>& msgTypeList,
                                  std::uint16_t nodeType,
                                  std::uint16_t taskType,
                                  const TaskInterface* subscriber) noexcept;
        void UnSubscribeMsgTypeList(std::uint16_t nodeType, std::uint16_t taskType, const TaskInterface* subscriber) noexcept;
        void UnSubscribeMsgTypeList(std::uint16_t nodeType, const TaskInterface* subscriber) noexcept;
        void getNodeTaskPairMsgTypeList(std::list<SNodeTaskPairMsgTypeList>& lst) noexcept;

        std::int32_t SendMsgByTypeID(Message* msg, std::uint16_t taskType, std::uint16_t taskID) noexcept;
        std::int32_t SendMsgByType(Message* msg, std::uint16_t taskType) noexcept;

        template <typename MSG_TYPE>
        void broadcastMessage(MSG_TYPE& msg) noexcept
        {
            AcquireRead();
            for (const auto& [key, task] : m_idTaskMap)
            {
                if (RUNTIME_CORE_UNLIKELY(task->PostTaskMsg(msg) != 0))
                {
                    RUNTIME_CORE_RUN_WARNING_LOG("PostTaskMsg failed during broadcast: type={}, id={}",
                                                 task->getTaskType(),
                                                 task->getTaskID());
                }
            }
            ReleaseRead();
        }

        template <typename MSG_TYPE>
        void broadcastMessage(MSG_TYPE& msg, std::uint16_t filteredTaskType, std::uint16_t filteredTaskID) noexcept
        {
            AcquireRead();
            for (const auto& [key, task] : m_idTaskMap)
            {
                if (task->getTaskType() == filteredTaskType && task->getTaskID() == filteredTaskID)
                {
                    continue;
                }
                if (RUNTIME_CORE_UNLIKELY(task->PostTaskMsg(msg) != 0))
                {
                    RUNTIME_CORE_RUN_WARNING_LOG("PostTaskMsg failed during broadcast (filtered): type={}, id={}",
                                                 task->getTaskType(),
                                                 task->getTaskID());
                }
            }
            ReleaseRead();
        }

        template <typename MSG_TYPE>
        std::int32_t SendSysMsg(MSG_TYPE& msg, std::uint16_t taskType, std::uint16_t taskID) noexcept
        {
            AcquireRead();
            const auto it = m_idTaskMap.find(MakeKey(taskType, taskID));
            if (RUNTIME_CORE_UNLIKELY(it == m_idTaskMap.end()))
            {
                ReleaseRead();
                return -1;
            }

            const std::int32_t rc = it->second->PostTaskSysMsg(msg);
            if (RUNTIME_CORE_UNLIKELY(rc != 0))
            {
                RUNTIME_CORE_RUN_WARNING_LOG("PostTaskSysMsg failed: type={}, id={}", taskType, taskID);
            }
            ReleaseRead();
            return rc;
        }

        TaskInterface* getTask(std::uint16_t taskType, std::uint16_t taskID) noexcept;
        void getTaskListByType(std::vector<TaskInterface*>& rTaskList, std::uint16_t taskType) noexcept;
        void getTaskList(std::list<TaskInterface*>& taskLst) noexcept;
        void getTaskListImpl(std::list<TaskInterface*>& taskLst) noexcept;

        void AcquireWrite() noexcept;
        void AcquireRead() noexcept;
        void ReleaseRead() noexcept;
        void ReleaseWrite() noexcept;

    private:
        DispatcherCenter() noexcept;
        DispatcherCenter(const DispatcherCenter&) = delete;
        DispatcherCenter& operator=(const DispatcherCenter&) = delete;

        void Clear() noexcept;
        void ClearImpl() noexcept;

        [[nodiscard]] static TypeIdPair MakeKey(std::uint16_t taskType, std::uint16_t taskID) noexcept;

        std::int32_t registerTaskImpl(TaskInterface* task, std::uint16_t taskType, std::uint16_t taskID) noexcept;
        std::int32_t registerTaskImpl(TaskInterface* task) noexcept;
        TaskInterface* unregisterTaskImpl(std::uint16_t taskType, std::uint16_t taskID) noexcept;
        std::int32_t eraseTask(std::uint16_t taskType, std::uint16_t taskID) noexcept;

        std::uint16_t AllocatedTypeID() noexcept;
        std::int32_t SubscribeMsgTypeListImpl(const std::list<std::uint16_t>& msgTypeList,
                                              std::uint16_t nodeType,
                                              std::uint16_t taskType) noexcept;
        void broadcastMessageDispatcherInfoChange(const TaskInterface* subscriber) noexcept;

    private:
        RwThreadMutex m_TaskMutex;
        type_id_task_map_type m_idTaskMap;
        type_task_map_type m_typeTaskMap;
        nodetask2msgtypes m_msgTypeListMap;
        type_id_task_map_type m_pendingDestroyTaskMap;
        std::uint16_t m_allocatedTypeIDSeq = 0;
    };
} // namespace runtime
