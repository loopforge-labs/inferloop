// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/sync_msg_register.h"

#include "runtime_core/outbound_message.h"

#include "runtime_core/log.h"

inline std::uint16_t runtime::TaskInterface::getTaskType() const noexcept
{
    return m_type;
}

inline std::uint16_t runtime::TaskInterface::getTaskID() const noexcept
{
    return m_id;
}

inline void runtime::TaskInterface::setTaskType(const std::uint16_t type) noexcept
{
    m_type = type;
}

inline void runtime::TaskInterface::setTaskID(const std::uint16_t id) noexcept
{
    m_id = id;
}

template <typename T>
std::int32_t runtime::TaskInterface::PostTaskMsg(T& t) noexcept
{
    static_assert(std::is_convertible<decltype(T::MSG_TYPE), std::uint16_t>::value,
                  "Message type T must have a static constexpr member MSG_TYPE convertible to std::uint16_t");
    Message* const message = runtime::prepareMessage(t);

    if (RUNTIME_CORE_UNLIKELY(!message))
    {
        return -1;
    }

    message->m_service = nullptr;

    if (RUNTIME_CORE_UNLIKELY(this->PostMsg(message) != 0))
    {
        runtime::destroyEncodedValue(t, message);
        deleteMessage(message);
        return -1;
    }
    return 0;
}

template <typename T>
std::int32_t runtime::TaskInterface::PostTaskSysMsg(T& t) noexcept
{
    static_assert(std::is_convertible<decltype(T::MSG_TYPE), std::uint16_t>::value,
                  "Message type T must have a static constexpr member MSG_TYPE convertible to std::uint16_t");
    SyncMessageRegistry::SyncMessageContext context;
    t.m_sysID = SyncMessageRegistry::Instance().RegSyncMsg(context);

    std::int32_t res = PostTaskMsg(t);
    if (RUNTIME_CORE_LIKELY(res == 0))
    {
        context.Acquire();

        if (context.isProcessed())
        {
            context.Release();
            res = 0;
        }
        else
        {
            const auto waitResult = context.Wait();

            if (RUNTIME_CORE_UNLIKELY(waitResult == SyncMessageRegistry::SyncMessageContext::WaitResult::TIMEOUT))
            {
                RUNTIME_CORE_RUN_WARNING_LOG("Sync message timeout ({}s): sysID={}, msgType={}, task=[{}-{}]",
                                    SyncMessageRegistry::SyncMessageContext::getWaitTimeoutSeconds(),
                                    t.m_sysID, T::MSG_TYPE, this->getTaskType(), this->getTaskID());
                res = -1;
            }
            else if (RUNTIME_CORE_UNLIKELY(!context.isProcessed()))
            {
                RUNTIME_CORE_RUN_WARNING_LOG("Sync message not processed: sysID={}, msgType={}, task=[{}-{}]",
                                    t.m_sysID, T::MSG_TYPE, this->getTaskType(), this->getTaskID());
                res = -1;
            }
            else
            {
                res = 0;
            }

            context.Release();
        }
    }
    else
    {
        RUNTIME_CORE_RUN_WARNING_LOG("PostTaskMsg failed for sync message: sysID={}", t.m_sysID);
    }
    SyncMessageRegistry::Instance().UnregisterSyncMsg(t.m_sysID);

    return res;
}
