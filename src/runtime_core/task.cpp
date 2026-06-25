// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/project_assert.h"

#include "runtime_core/log.h"
#include <sys/prctl.h>

#include "runtime_core/configure/configure.h"
#include "runtime_core/app_manager.h"
#include "runtime_core/dispatcher/dispatcher_center.h"
#include "runtime_core/os/os_time.h"
#include "runtime_core/os/os_thread.h"
#include "runtime_core/task.h"
#include "runtime_core/msg_type_utils.h"

namespace
{
    /**
     * @brief Parameters passed to the newly created thread for initialization synchronization.
     */
    struct SInitThreadParam
    {
        runtime::Task* m_task = nullptr;
        std::uint32_t m_sysID = 0;
    };

    [[nodiscard]] bool isCurrentWorkerThread(const runtime::ThreadManager::ThreadHandle& hThread) noexcept
    {
        if (!hThread.isValid())
        {
            return false;
        }

        return ::pthread_equal(hThread.Get(), runtime::socket::ThreadSelf());
    }
} // namespace

runtime::Task::Task() noexcept
    : m_keepRunning(true)
// m_hThread automatically initialized to invalid by ThreadHandle()
{
}

runtime::Task::~Task() noexcept = default;

std::int32_t runtime::Task::Init() noexcept
{
    // Define error codes
    // Define and initialize thread stack size
    static constexpr std::size_t KB = 1024;
    static constexpr std::size_t MB = KB * 1024;
    constexpr std::int32_t minStackSizeMB = ThreadManager::kMinStackSize / MB;

    // Get configured stack size
    std::int32_t threadStackSizeMB = 0;
    if (Config::getProfileInteger("task_stack_size", threadStackSizeMB))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Missing 'task_stack_size' config...");
        threadStackSizeMB = minStackSizeMB;
    }

    // Validate stack size
    if (threadStackSizeMB < minStackSizeMB)
    {
        RUNTIME_CORE_RUN_INFO_LOG("Configured stack size too small ({} MB). Using minimum: {} MB",
                  threadStackSizeMB, minStackSizeMB);
        threadStackSizeMB = minStackSizeMB;
    }

    // Allocate thread parameters
    try
    {
        auto param = std::make_unique<SInitThreadParam>();
        param->m_task = this;

        // Setup synchronization using SyncMessageRegistry.
        // This ensures that Init() does not return until the new thread
        // has completed its own initialization (OnInit()).
        SyncMessageRegistry::SyncMessageContext context;
        param->m_sysID = SyncMessageRegistry::Instance().RegSyncMsg(context);
        const std::uint32_t sysId = param->m_sysID; // cache before transferring ownership
        context.Acquire();

        // Create thread
        // CRITICAL: Only release ownership if thread creation succeeds
        if (RUNTIME_CORE_UNLIKELY(ThreadManager::Instance().CreateThread(m_hThread.getRef(), ThreadFunction, param.get(),
                                                     static_cast<ThreadManager::stack_size_type>(threadStackSizeMB) * MB, ThreadManager::ThreadJoinPolicy::kJoinable)))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("event=thread_create_failed task_type={} task_id={}",
                              getTaskType(), getTaskID());
            // param still owned by unique_ptr, will be auto-deleted
            context.Release();
            SyncMessageRegistry::Instance().UnregisterSyncMsg(sysId);
            return -1;
        }

        // Thread created successfully - transfer ownership to thread
        [[maybe_unused]] auto* raw_param = param.release();

        // Wait for initialization
        const auto waitResult = context.Wait();

        // Check result
        bool success = false;
        if (RUNTIME_CORE_UNLIKELY(waitResult == SyncMessageRegistry::SyncMessageContext::WaitResult::TIMEOUT))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("event=thread_init_timeout task_type={} task_id={} timeout_s={}",
                              getTaskType(), getTaskID(),
                              SyncMessageRegistry::SyncMessageContext::getWaitTimeoutSeconds());
            success = false;
        }
        else
        {
            success = context.isProcessed();
            if (RUNTIME_CORE_UNLIKELY(!success))
            {
                RUNTIME_CORE_RUN_ERROR_LOG("event=thread_init_failed task_type={} task_id={}",
                                  getTaskType(), getTaskID());
            }
        }

        context.Release();
        SyncMessageRegistry::Instance().UnregisterSyncMsg(sysId);

        if (RUNTIME_CORE_UNLIKELY(!success))
        {
            return -1;
        }

        return 0;
    }
    catch (const std::bad_alloc&)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("event=thread_param_allocation_failed task_type={} task_id={}",
                          getTaskType(), getTaskID());
        return -1;
    }
}

runtime::RES_TYPE runtime::Task::Exit(const EXIT_TASK_PARAM param) noexcept
{
    switch (param)
    {
        case EXIT_TASK_PARAM::kStopTask:
        {
            if (isCurrentWorkerThread(m_hThread))
            {
                // Worker-thread self-stop must not synchronously post to itself.
                // Stop the parent task loop directly and let the thread unwind.
                m_keepRunning = false;
                break;
            }

            StopServiceMessage msg;
            // Post a synchronous message to stop the task's service loop.
            // The caller typically waits for this operation to complete.
            if (RUNTIME_CORE_UNLIKELY(this->PostTaskSysMsg(msg) != 0))
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Failed to post stop message");
                return runtime::RES_TYPE::kTaskType; // Indicate failure or specific result type.
            }
            break;
        }
        case EXIT_TASK_PARAM::kExitTask:
        {
            if (isCurrentWorkerThread(m_hThread))
            {
                // Worker-thread self-exit: stop the run loop; ThreadFunction joins after OnRun().
                m_keepRunning = false;
                break;
            }

            ExitServiceMessage msg;
            // Post an asynchronous message to the task's own queue.
            // This message handler (onMessage for ExitServiceMessage) should set m_keepRunning = false.
            if (RUNTIME_CORE_UNLIKELY(this->PostTaskMsg(msg) != 0))
            {
                RUNTIME_CORE_RUN_WARNING_LOG("PostTaskMsg(ExitServiceMessage) failed for task:[{}-{}]", getTaskType(), getTaskID());
                m_keepRunning = false;
            }

            if (RUNTIME_CORE_LIKELY(m_hThread.isValid()))
            {
                const auto joinRes = m_hThread.Join();
                if (RUNTIME_CORE_UNLIKELY(joinRes != 0))
                {
                    RUNTIME_CORE_RUN_ERROR_LOG("event=thread_join_failed task_type={} task_id={} result={}",
                                      getTaskType(), getTaskID(), joinRes);
                }
            }
            else
            {
                RUNTIME_CORE_RUN_WARNING_LOG("event=thread_join_skipped task_type={} task_id={} reason=invalid_handle",
                                    getTaskType(), getTaskID());
            }
            break;
        }
        default:
        {
            RUNTIME_CORE_ASSERT(false); // Invalid task exit parameter, triggers assertion in debug builds.
            RUNTIME_CORE_RUN_ERROR_LOG("Invalid exit parameter: {}", static_cast<int>(param));
            break;
        }
    }

    // Default return type, its specific meaning depends on project conventions.
    return runtime::RES_TYPE::kTaskType;
}

std::int32_t runtime::Task::OnInit() noexcept
{
    // Base task initialization: message subscription is handled by MessageReactor.
    return 0;
}

std::int32_t runtime::Task::OnExit() noexcept
{
    std::int32_t ret = 0;


    if (!AppManager::Instance()->isAppExited())
    {
        // Thread is exiting: remove from active and pending-destroy maps without delayed-destroy retention.
        if (RUNTIME_CORE_UNLIKELY(!DispatcherCenter::Instance().UnregisterTaskImmediate(getTaskType(), getTaskID())))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to unregister task [{}-{}]", getTaskType(), getTaskID());
            ret = -1;
        }

        // Unsubscribe from messages
        DispatcherCenter::Instance().UnSubscribeMsgTypeList(AppManager::Instance()->getNodeType(), getTaskType(), this);
    }

    return ret;
}

void runtime::Task::setAffinity() noexcept
{
    ThreadManager::Instance().setAffinity();
}

void runtime::Task::processMessage(MessagePtr message) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(!message))
    {
        return;
    }

    switch (message->getMsgType())
    {
        case runtime::StopServiceMessage::MSG_TYPE:
        {
            runtime::StopServiceMessage decodedMsg;
            if (RUNTIME_CORE_LIKELY(runtime::decodeMessage(decodedMsg, message) == 0))
            {
                this->onMessage(decodedMsg, message);
            }
            break;
        }
        case runtime::ExitServiceMessage::MSG_TYPE:
        {
            runtime::ExitServiceMessage decodedMsg;
            if (RUNTIME_CORE_LIKELY(runtime::decodeMessage(decodedMsg, message) == 0))
            {
                this->onMessage(decodedMsg, message);
            }
            break;
        }
        case runtime::GarbageReclaimMessage::MSG_TYPE:
        {
            runtime::GarbageReclaimMessage decodedMsg;
            if (RUNTIME_CORE_LIKELY(runtime::decodeMessage(decodedMsg, message) == 0))
            {
                this->onMessage(decodedMsg, message);
            }
            break;
        }
        default:
        {
            RUNTIME_CORE_RUN_FINE_LOG_SUP("Unknown message type: {} ({})", getMsgTypeName(message->getMsgType()), message->getMsgType());
            break;
        }
    }
}

void runtime::Task::onMessage([[maybe_unused]] const StopServiceMessage& msg, [[maybe_unused]] const Message* message) noexcept
{
    SyncMessageRegistry::Instance().Signal(msg.m_sysID, true);
}

void runtime::Task::onMessage([[maybe_unused]] const ExitServiceMessage& msg, [[maybe_unused]] Message* message) noexcept
{
    m_keepRunning = false;
}

void runtime::Task::onMessage([[maybe_unused]] const GarbageReclaimMessage& msg, [[maybe_unused]] const Message* message) noexcept
{
}

void runtime::Task::ThreadFunction(void* arg) noexcept
{
    // Validate input parameter
    if (RUNTIME_CORE_UNLIKELY(!arg))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Null argument provided to ThreadFunction");
        return;
    }

    // Use unique_ptr to ensure cleanup regardless of control flow
    std::unique_ptr<SInitThreadParam> param(static_cast<SInitThreadParam*>(arg));
    Task* task = param->m_task;

    if (RUNTIME_CORE_UNLIKELY(!task))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Null task pointer in thread parameters");
        SyncMessageRegistry::Instance().Signal(param->m_sysID, false);
        return;  // param auto-deleted by unique_ptr
    }


    // Set a descriptive name for the thread, aiding in debugging.
    task->setThreadName();

    // Attempt to initialize the task.
    const std::uint32_t sysId = param->m_sysID;  // Cache before releasing
    param.reset();  // Release param early - no longer needed

    if (RUNTIME_CORE_LIKELY(task->OnInit() == 0))
    {
        // Signal creating thread that initialization succeeded
        SyncMessageRegistry::Instance().Signal(sysId, true);
        task->OnRun();
    }
    else
    {
        // Signal creating thread that initialization failed
        SyncMessageRegistry::Instance().Signal(sysId, false);
        RUNTIME_CORE_RUN_WARNING_LOG("event=task_oninit_failed task_type={} task_id={}",
                            task->getTaskType(), task->getTaskID());
    }

    // Perform task cleanup regardless of initialization result.
    task->OnExit();
}

void runtime::Task::setThreadName() noexcept
{
    // Create short, unique thread name: "t<type>-<id>"
    // Example: "t1-5" for task type 1, ID 5
    // Keeps names under 16 chars (Linux limit) even for max values (t65535-65535 = 12 chars)
    RuntimeString threadName;
    threadName.Format("t{}-{}", getTaskType(), getTaskID());

    // ThreadManager handles Linux thread-name truncation and application.
    ThreadManager::setCurrentThreadName(threadName.c_str());
}
