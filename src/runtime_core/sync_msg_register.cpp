// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"
#include "runtime_core/mutex/guard.h"
#include "runtime_core/configure/configure.h"
#include "runtime_core/sync_msg_register.h"

// Note: m_syncMsgRegister and m_syncMsgRegisterMutex are no longer needed
// as Instance() now uses C++11 function-local static initialization
// Keeping m_syncMsgRegisterMutex for RegSyncMsg/UnregisterSyncMsg/Signal synchronization

void runtime::SyncMessageRegistry::SyncMessageContext::Signal() noexcept
{
    m_event.Signal();
}

bool runtime::SyncMessageRegistry::SyncMessageContext::isProcessed() const noexcept
{
    return m_processed;
}

void runtime::SyncMessageRegistry::SyncMessageContext::setProcessedFlag(const bool processed) noexcept
{
    m_processed = processed;
}

void runtime::SyncMessageRegistry::SyncMessageContext::Acquire() noexcept
{
    m_event.Acquire();
}

void runtime::SyncMessageRegistry::SyncMessageContext::Release() noexcept
{
    m_event.Release();
}

runtime::SyncMessageRegistry::SyncMessageContext::WaitResult
runtime::SyncMessageRegistry::SyncMessageContext::Wait() noexcept
{
    const bool success = m_event.Wait(getWaitTimeoutSeconds());
    return success ? WaitResult::SUCCESS : WaitResult::TIMEOUT;
}

std::uint32_t runtime::SyncMessageRegistry::SyncMessageContext::getWaitTimeoutSeconds() noexcept
{
    std::int32_t timeoutSeconds = static_cast<std::int32_t>(K_DEFAULT_WAIT_TIMEOUT_VALUE);

    if (Config::getProfileInteger("sys_param", "sync_message_wait_timeout_sec", timeoutSeconds) != 0)
    {
        (void) Config::getProfileInteger("sync_message_wait_timeout_sec", timeoutSeconds);
    }

    timeoutSeconds = std::clamp(timeoutSeconds,
                                static_cast<std::int32_t>(K_MIN_WAIT_TIMEOUT_VALUE),
                                static_cast<std::int32_t>(K_MAX_WAIT_TIMEOUT_VALUE));
    return static_cast<std::uint32_t>(timeoutSeconds);
}

runtime::SyncMessageRegistry::SyncMessageRegistry() noexcept
    : m_syncMsgID(0)
{
}

std::uint32_t runtime::SyncMessageRegistry::RegSyncMsg(SyncMessageContext& context) noexcept
{
    const MutexGuard guard(m_syncMsgRegisterMutex);

    // Generate next UID (skip zero as it indicates failure)
    if (RUNTIME_CORE_UNLIKELY(++ m_syncMsgID == 0))
    {
        m_syncMsgID = 1;
    }

    m_syncCtrlMsgMap.emplace(m_syncMsgID, &context);
    return m_syncMsgID;
}

void runtime::SyncMessageRegistry::Signal(const std::uint32_t sysID, const bool processedFlag) noexcept
{
    const MutexGuard guard(m_syncMsgRegisterMutex);
    const auto it = m_syncCtrlMsgMap.find(sysID);
    if (RUNTIME_CORE_UNLIKELY(it == m_syncCtrlMsgMap.end()))
    {
        return;
    }

    SyncMessageContext* const context = it->second;
    
    // CRITICAL: Must complete all context operations while holding m_syncMsgRegisterMutex
    // to prevent use-after-free race condition where waiter thread destroys context
    // before Signal() completes.
    // // Race condition scenario without this protection:
    // 1. Signaler: context->Release() + context->Signal()
    // 2. Waiter: wakes up, releases lock, calls UnregisterSyncMsg(), context destructs
    // 3. Signaler: context->Signal() accesses freed memory ← BUG!
    // // By keeping m_syncMsgRegisterMutex locked until Signal() completes, we ensure
    // the waiter cannot call UnregisterSyncMsg() until we're done with context.
    context->Acquire();
    context->setProcessedFlag(processedFlag);
    context->Release();
    context->Signal();
    
    // m_syncMsgRegisterMutex is released here by MutexGuard destructor,
    // allowing waiter to proceed with UnregisterSyncMsg() safely.
}

std::int32_t runtime::SyncMessageRegistry::UnregisterSyncMsg(const std::uint32_t sysID) noexcept
{
    const MutexGuard guard(m_syncMsgRegisterMutex);

    if (const auto it = m_syncCtrlMsgMap.find(sysID); it != m_syncCtrlMsgMap.end())
    {
        m_syncCtrlMsgMap.erase(it);

        return 0;
    }

    return -1;
}

runtime::SyncMessageRegistry& runtime::SyncMessageRegistry::Instance() noexcept
{
    // C++11 guarantees thread-safe initialization of function-local static objects
    // This eliminates the DCLP (Double-Checked Locking Pattern) issues with memory ordering
    static SyncMessageRegistry instance;
    return instance;
}
