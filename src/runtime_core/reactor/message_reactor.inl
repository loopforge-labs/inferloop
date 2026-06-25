// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/log.h"

// ============================================================================
// MessageReactor: Lifecycle management
// ============================================================================

template <typename BASE_TYPE>
runtime::MessageReactor<BASE_TYPE>::~MessageReactor() noexcept = default;

/**
 * @brief Initialize message reactor in main thread (before reactor thread starts)
 * 
 * Initialization sequence:
 * 1. Open message pipe (creates pipe FDs for cross-thread notification)
 * 2. Initialize base task (creates reactor thread, which will call OnInit())
 * 
 * @return 0 on success, -1 on failure
 * @note Message pipe must be created BEFORE thread starts, as reactor thread needs it immediately
 */
template <typename BASE_TYPE>
std::int32_t runtime::MessageReactor<BASE_TYPE>::Init() noexcept
{
    // Open message pipe (create pipe FDs for cross-thread notification)
    // Must be done BEFORE thread creation, as reactor thread needs it immediately
    if (RUNTIME_CORE_UNLIKELY(m_msgChannel.Open() != 0))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to open message pipe");
        return -1;
    }

    // Initialize base task (creates reactor thread, which will call OnInit())
    if (RUNTIME_CORE_UNLIKELY(BASE_TYPE::Init() != 0))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to initialize base task");
        m_msgChannel.Close();
        return -1;
    }

    return 0;
}

/**
 * @brief Initialize message reactor in reactor thread (after base reactor initialized)
 * 
 * This runs in the newly created reactor thread, AFTER BASE_TYPE::OnInit() has set up
 * the event loop resources. Now it's safe to register the pipe
 * handler that will wake the reactor when messages arrive.
 * 
 * @return 0 on success, -1 on failure
 * @note Called automatically by BASE_TYPE::Init() in reactor thread context
 */
template <typename BASE_TYPE>
std::int32_t runtime::MessageReactor<BASE_TYPE>::OnInit() noexcept
{
    // Initialize base reactor first so the event loop is ready.
    if (RUNTIME_CORE_UNLIKELY(BASE_TYPE::OnInit() != 0))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to initialize base reactor");
        return -1;
    }

    // Register pipe handler to wake reactor when messages arrive
    if (RUNTIME_CORE_UNLIKELY(InitChannelHandler() != 0))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to register message pipe handler");
        return -1;
    }

    // Subscribe message types for this reactor (builds global routing and triggers notify to other tasks)
    this->SubscribeMsgTypeList();

    // Build local routing cache after base init + subscription.
    syncLocalDispatchCache();

    return 0;
}

/**
 * @brief Cleanup message reactor during shutdown (runs in reactor thread)
 * 
 * Shutdown sequence:
 * 1. Drain message queue: pop all pending messages
 * 2. Deallocate messages WITHOUT processing (avoid new sends during shutdown)
 * 3. Close message pipe
 * 4. Unregister pipe handler while the base reactor is still alive
 * 5. Call base reactor exit to clean up event loop resources
 * 
 * @return Result from BASE_TYPE::OnExit()
 * @note Messages are deallocated, NOT processed, to prevent leaks from tasks in "pending destroy" state
 */
template <typename BASE_TYPE>
std::int32_t runtime::MessageReactor<BASE_TYPE>::OnExit() noexcept
{
    // Stop routing immediately (avoid using stale task pointers during shutdown)
    clearLocalDispatchCache();

    // Step 1: Drain the retained thread-mutex queue.
    Message* message = nullptr;
    m_msgChannel.PopAll(message);

    // Step 2: Deallocate messages WITHOUT processing business logic
    // CRITICAL: Processing messages during shutdown can cause new sends to tasks in
    // "pending destroy" state, leading to memory leaks (target's queue already cleaned)
    while (RUNTIME_CORE_LIKELY(message != nullptr))
    {
        Message* next = message->m_next;
        if (const std::uint32_t sysID = message->getSyncMsgID(); sysID != 0)
        {
            SyncMessageRegistry::Instance().Signal(sysID, false);
        }
        this->deallocateMessage(message);  // Just deallocate, don't call processMessage()
        message = next;
    }
    
    // Step 3: Unregister pipe handler before base exit tears down the reactor.
    ExitPipeHandler();

    // Step 4: Close message pipe
    m_msgChannel.Close();
    
    // Step 5: Cleanup base reactor resources.
    return BASE_TYPE::OnExit();
}

// ============================================================================
// MessageReactor: Dispatcher access & sync
// ============================================================================

template <typename BASE_TYPE>
inline void runtime::MessageReactor<BASE_TYPE>::Sync() noexcept
{
    syncLocalDispatchCache();
}

template <typename BASE_TYPE>
void runtime::MessageReactor<BASE_TYPE>::syncLocalDispatchCache() noexcept
{
    std::list<TaskInterface*> taskLst;
    local_type_id_task_map_type newIDMap;
    local_type_task_map_type newTypeMap;
    local_msg_map_type newMsgMap;
    bool success = true;

    newIDMap.max_load_factor(0.7f);
    newTypeMap.max_load_factor(0.7f);
    newMsgMap.max_load_factor(0.7f);
    newIDMap.reserve(256);
    newTypeMap.reserve(64);
    newMsgMap.reserve(64);

    {
        class ReadLockGuard
        {
        public:
            ReadLockGuard() noexcept { DispatcherCenter::Instance().AcquireRead(); }
            ~ReadLockGuard() noexcept { DispatcherCenter::Instance().ReleaseRead(); }
            ReadLockGuard(const ReadLockGuard&) = delete;
            ReadLockGuard& operator=(const ReadLockGuard&) = delete;
        } lockGuard;

        DispatcherCenter::Instance().getTaskListImpl(taskLst);

        for (const auto task : taskLst)
        {
            if (task == nullptr)
            {
                continue;
            }

            const std::uint16_t taskType = task->getTaskType();
            const std::uint16_t taskID = task->getTaskID();
            const TypeIdPair key(taskType, taskID);

            try
            {
                const auto [idIt, inserted] = newIDMap.emplace(key, task);
                (void)idIt;
                if (!inserted)
                {
                    RUNTIME_CORE_RUN_ERROR_LOG("Duplicate task key when rebuilding routing cache. type:{}, id:{}",
                                               taskType,
                                               taskID);
                    success = false;
                    break;
                }
            }
            catch (const std::exception& e)
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Exception during local routing cache rebuild: {}", e.what());
                success = false;
                break;
            }

            try
            {
                auto it = newTypeMap.find(taskType);
                if (it == newTypeMap.end())
                {
                    const auto [newIt, inserted] = newTypeMap.emplace(taskType, local_type_task_type{});
                    if (!inserted)
                    {
                        RUNTIME_CORE_RUN_ERROR_LOG("Failed to create local type bucket. type:{}", taskType);
                        success = false;
                        break;
                    }
                    it = newIt;
                }

                if (it->second.InsertTask(task) != 0)
                {
                    RUNTIME_CORE_RUN_ERROR_LOG("Failed to insert task into local type bucket. type:{}, id:{}",
                                               taskType,
                                               taskID);
                    success = false;
                    break;
                }
            }
            catch (const std::exception& e)
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Exception during local type bucket rebuild: {}", e.what());
                success = false;
                break;
            }
        }

        if (!success)
        {
            return;
        }

        std::list<SNodeTaskPairMsgTypeList> lst;
        DispatcherCenter::Instance().getNodeTaskPairMsgTypeList(lst);

        try
        {
            for (const auto& item : lst)
            {
                const auto nodeType = item.m_nodeTaskPair.getType();
                const auto taskType = item.m_nodeTaskPair.getID();
                for (const auto msgType : item.m_msgTypeList)
                {
                    newMsgMap.emplace(msgType, TypeIdPair(nodeType, taskType));
                }
            }
        }
        catch (const std::exception& e)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Exception during local message route rebuild: {}", e.what());
            return;
        }
    }

    m_localIdTaskMap.swap(newIDMap);
    m_localTypeTaskMap.swap(newTypeMap);
    m_localMsgTypeMap.swap(newMsgMap);
}

template <typename BASE_TYPE>
void runtime::MessageReactor<BASE_TYPE>::clearLocalDispatchCache() noexcept
{
    m_localMsgTypeMap.clear();
    m_localTypeTaskMap.clear();
    m_localIdTaskMap.clear();
}

template <typename BASE_TYPE>
std::optional<runtime::TypeIdPair> runtime::MessageReactor<BASE_TYPE>::getNodeTaskPair(
    const std::uint16_t msgType) const noexcept
{
    const auto it = m_localMsgTypeMap.find(msgType);
    if (RUNTIME_CORE_LIKELY(it != m_localMsgTypeMap.end()))
    {
        return it->second;
    }
    return std::nullopt;
}

template <typename BASE_TYPE>
std::int32_t runtime::MessageReactor<BASE_TYPE>::sendLocalByTypeId(Message* message,
                                                                   const std::uint16_t type,
                                                                   const std::uint16_t id) noexcept
{
    const auto it = m_localIdTaskMap.find(TypeIdPair(type, id));
    if (RUNTIME_CORE_UNLIKELY(it == m_localIdTaskMap.end()))
    {
        return -1;
    }
    return it->second->PostMsg(message);
}

template <typename BASE_TYPE>
std::int32_t runtime::MessageReactor<BASE_TYPE>::sendLocalByType(Message* message,
                                                                 const std::uint16_t type) noexcept
{
    const auto it = m_localTypeTaskMap.find(type);
    if (RUNTIME_CORE_UNLIKELY(it == m_localTypeTaskMap.end()))
    {
        return -1;
    }
    return it->second.getTask()->PostMsg(message);
}

template <typename BASE_TYPE>
inline void runtime::MessageReactor<BASE_TYPE>::getSubMsgTypeList([[maybe_unused]] std::list<std::uint16_t>& msgTypeList) noexcept
{
}

template <typename BASE_TYPE>
inline void runtime::MessageReactor<BASE_TYPE>::SubscribeMsgTypeList() noexcept
{
    std::list<std::uint16_t> msgTypeList;
    this->getSubMsgTypeList(msgTypeList);
    if (!msgTypeList.empty())
    {
        DispatcherCenter::Instance().SubscribeMsgTypeList(msgTypeList,
                                                          AppManager::Instance()->getNodeType(),
                                                          this->getTaskType(),
                                                          this);
    }
}

template <typename BASE_TYPE>
inline void runtime::MessageReactor<BASE_TYPE>::processMessage(MessagePtr message) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(!message))
    {
        return;
    }

    switch (message->getMsgType())
    {
        case runtime::DispatchInfoChangedNotification::MSG_TYPE:
        {
            // Refresh local routing cache.
            // Decode is optional here (no meaningful fields), but keep it for consistency.
            runtime::DispatchInfoChangedNotification decodedMsg;
            if (RUNTIME_CORE_LIKELY(runtime::decodeMessage(decodedMsg, message) == 0))
            {
                syncLocalDispatchCache();
            }
            else
            {
                RUNTIME_CORE_RUN_WARNING_LOG("Failed to decode DispatchInfoChangedNotification");
            }
            break;
        }
        case runtime::StopServiceMessage::MSG_TYPE:
        {
            // Ensure routing cache is cleared before task is stopped.
            clearLocalDispatchCache();
            BASE_TYPE::processMessage(message);
            break;
        }
        default:
        {
            BASE_TYPE::processMessage(message);
            break;
        }
    }
}

// ============================================================================
// MessageReactor: Message routing (hot path - performance critical)
// ============================================================================

/**
 * @brief Route message by type-ID (hot path: optimized for local dispatcher hit)
 * 
 * Message routing strategy:
 * 1. Try local dispatcher first (95%+ hit rate, inlined fast path)
 * 2. Fall back to global dispatcher if local miss (cold path, separate function)
 * 
 * @param message Message to send (caller transfers ownership on success)
 * @param type Target service type
 * @param id Target service ID
 * @return 0 on success, -1 on failure (caller must deallocate message)
 */
template <typename BASE_TYPE>
std::int32_t runtime::MessageReactor<BASE_TYPE>::sendMessage(Message* message, const std::uint16_t type, const std::uint16_t id) noexcept
{
    // Fast path: local dispatcher (inlined, typically succeeds 95%+ of the time)
    if (RUNTIME_CORE_LIKELY(sendLocalByTypeId(message, type, id) == 0))
    {
        return 0;
    }

    // Cold path: global dispatcher fallback (noinlined, rare case)
    return sendMessageByTypeIdFallback(message, type, id);
}

/**
 * @brief Global dispatcher fallback path (cold path, noinlined for I-cache optimization)
 * 
 * This is called when local dispatcher doesn't have the target task registered.
 * Tries global dispatcher, and sends notification to self if successful (for cache update).
 * 
 * @return 0 on success, -1 on failure (caller must deallocate message)
 */
template <typename BASE_TYPE>
std::int32_t runtime::MessageReactor<BASE_TYPE>::sendMessageByTypeIdFallback(Message* message, const std::uint16_t type, const std::uint16_t id) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(DispatcherCenter::Instance().SendMsgByTypeID(message, type, id) != 0))
    {
        // Keep this path quiet to avoid repeated routing-fallback noise.
        // RUNTIME_CORE_RUN_ERROR_LOG("Failed to send message to type-ID [{}-{}]", type, id);
        return -1;  // Caller must deallocate
    }

    // Global dispatcher succeeded, notify self to update local dispatcher cache
    DispatchInfoChangedNotification msg;
    Message* tempMessage = this->prepareTaskMessage(msg);

    if (RUNTIME_CORE_UNLIKELY(!tempMessage))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to create DispatcherInfoChangeNotify message");
        return 0;  // Original message sent successfully, notification failure is non-critical
    }

    // CRITICAL: This is a reactor/task-level notify message, do not route to any service object.
    tempMessage->m_service = nullptr;

    if (RUNTIME_CORE_UNLIKELY(this->PostMsg(tempMessage) != 0))
    {
        this->deallocateMessage(tempMessage);
    }

    return 0;
}

/// @brief Route message by type only (load-balanced to any service instance of this type)
template <typename BASE_TYPE>
std::int32_t runtime::MessageReactor<BASE_TYPE>::sendMessage(Message* message, const std::uint16_t type) noexcept
{
    // Fast path: local dispatcher
    if (RUNTIME_CORE_LIKELY(sendLocalByType(message, type) == 0))
    {
        return 0;
    }

    // Cold path: global dispatcher fallback
    return sendMessageByTypeFallback(message, type);
}

/// @brief Global dispatcher fallback for type-only routing (cold path)
template <typename BASE_TYPE>
std::int32_t runtime::MessageReactor<BASE_TYPE>::sendMessageByTypeFallback(Message* message, const std::uint16_t type) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(DispatcherCenter::Instance().SendMsgByType(message, type) != 0))
    {
        // Keep this path quiet to avoid repeated routing-fallback noise.
        // RUNTIME_CORE_RUN_ERROR_LOG("Failed to send message to type [{}]", type);
        return -1;  // Caller must deallocate
    }

    // Notify self to update local dispatcher cache
    DispatchInfoChangedNotification msg;
    const MessageAddress addr(this->getTaskType(), this->getTaskID());

    const auto ret = this->SendMsg(msg, addr);
    if (RUNTIME_CORE_UNLIKELY(ret != 0))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to send DispatcherInfoChangeNotify to self, ret={}", ret);
    }

    return 0;
}

// ============================================================================
// MessageReactor: Cross-thread message posting (entry point)
// ============================================================================

template <typename BASE_TYPE>
std::int32_t runtime::MessageReactor<BASE_TYPE>::sendMessage(Message* message, const MessageAddress& rDesAddr) noexcept
{
    const auto nodeType = rDesAddr.getNodeType();
    const auto nodeID = rDesAddr.getNodeID();

    const bool localNodeType = (nodeType == AppManager::getNodeType());
    const bool localNodeID = (nodeID == AppManager::getNodeID()) || (nodeID == kInvalidId);

    if (localNodeType && localNodeID)
    {
        return sendMessageByTypeId(message, rDesAddr.getServiceType(), rDesAddr.getServiceID());
    }

    if (nodeID == kInvalidId)
    {
        return this->sendMessage(message, nodeType);
    }

    return sendMessageByTypeId(message, nodeType, nodeID);
}


template <typename BASE_TYPE>
inline runtime::socket::handle_type runtime::MessageReactor<BASE_TYPE>::getChannelHandler() const noexcept
{
    return m_msgChannel.getHandle();
}

template <typename BASE_TYPE>
inline void runtime::MessageReactor<BASE_TYPE>::drainQueuedMessages(MessagePtr& msg) noexcept
{
    m_msgChannel.PopAll(msg);
}

template <typename BASE_TYPE>
template <typename Callback>
inline void runtime::MessageReactor<BASE_TYPE>::processQueuedMessages(Callback&& callback) noexcept
{
    m_msgChannel.ProcessMessages(std::forward<Callback>(callback));
}

// Message alloc/free implementation: retained standard allocator path.
template <typename BASE_TYPE>
inline runtime::Message* runtime::MessageReactor<BASE_TYPE>::allocateMessage(const std::uint32_t size) noexcept
{
    return newMessage(size);
}

template <typename BASE_TYPE>
inline void runtime::MessageReactor<BASE_TYPE>::deallocateMessage(Message* message) noexcept
{
    if (message)
    {
        deleteMessage(message);
    }
}

template <typename BASE_TYPE>
template <typename T>
runtime::Message* runtime::MessageReactor<BASE_TYPE>::prepareTaskMessage(T& t) noexcept
{
    std::size_t size = 0;
    t.getSerializedSize(size);

    Message* message = this->allocateMessage(static_cast<std::uint32_t>(size));
    if (RUNTIME_CORE_UNLIKELY(message == nullptr))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("event=allocate_message_failed msg_type={} size={}",
                          static_cast<std::int16_t>(T::MSG_TYPE), size);
        return nullptr;
    }

    message->setMsgType(T::MSG_TYPE);
    char* buf = message->getMsgBodyPtr();
    t.template encodeValue<NetItemEncoder>(buf);
    detail::setSyncMsgIDIfPresent(*message, t);
    return message;
}

/**
 * @brief Post message to this reactor's queue (CROSS-THREAD SAFE - key entry point)
 * 
 * This is THE entry point for cross-thread message forwarding:
 * 1. Other threads call PostMsg() to enqueue messages
 * 2. Message is added to queue + pipe is written to wake reactor
 * 3. Reactor thread wakes up, reads pipe, calls dequeueMessage()
 * 4. dequeueMessage() drains queue and processes messages in reactor thread
 * 
 * Result: Business logic runs in single reactor thread (NO concurrency concerns)
 * 
 * @param message Message to post (caller transfers ownership on success)
 * @return 0 on success, -1 if queue full
 * @note Thread-safe: can be called from any thread, including callback threads (e.g. CUDA host callback)
 */
template <typename BASE_TYPE>
inline std::int32_t runtime::MessageReactor<BASE_TYPE>::PostMsg(Message* message) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(QUEUE_STATUS::kPushFull == m_msgChannel.enqueueMessage(message)))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to post message: queue full");
        return -1;
    }
    return 0;
}

// ============================================================================
// MessageReactor: High-level message sending API
// ============================================================================
template <typename BASE_TYPE>
template <typename T>
std::int32_t runtime::MessageReactor<BASE_TYPE>::SendMsg(T& t, const MessageAddress& rDesAddr, const std::uint16_t srcType, const std::uint16_t srcID) noexcept
{
    Message* message = this->prepareTaskMessage(t);

    if (RUNTIME_CORE_UNLIKELY(!message))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[SendMsg] prepareMessage failed: MSG_TYPE={} dest=[{}-{}]",
                          static_cast<std::int16_t>(T::MSG_TYPE),
                          rDesAddr.getServiceType(), rDesAddr.getServiceID());
        return -1;
    }

    message->setSrcServiceType(srcType);
    message->setSrcServiceID(srcID);
    message->setDesServiceType(rDesAddr.getServiceType());
    message->setDesServiceID(rDesAddr.getServiceID());

    if (RUNTIME_CORE_UNLIKELY(this->sendMessage(message, rDesAddr) != 0))
    {
        RUNTIME_CORE_RUN_WARNING_LOG("[SendMsg] sendMessage failed: MSG_TYPE={} dest=[node={}-{}, svc={}-{}]",
                            static_cast<std::int16_t>(T::MSG_TYPE),
                            rDesAddr.getNodeType(), rDesAddr.getNodeID(),
                            rDesAddr.getServiceType(), rDesAddr.getServiceID());

        runtime::destroyEncodedValue(t, message);
        this->deallocateMessage(message);
        return -1;
    }

    return 0;
}

template <typename BASE_TYPE>
template <typename T>
inline std::int32_t runtime::MessageReactor<BASE_TYPE>::SendMsg(T& t, const MessageAddress& rDesAddr) noexcept
{
    return this->SendMsg(t, rDesAddr, this->getTaskType(), this->getTaskID());
}

template <typename BASE_TYPE>
template <typename T>
std::int32_t runtime::MessageReactor<BASE_TYPE>::SendMsg(T& t) noexcept
{
    // Modern C++17 style: std::optional with if-initializer.
    if (const auto pr = getNodeTaskPair(T::MSG_TYPE); RUNTIME_CORE_LIKELY(pr.has_value()))
    {
        // TypeIdPair uses (Type, ID) naming: getType() returns NodeType, getID() returns TaskType
        MessageAddress addr(pr->getType(), kInvalidId, pr->getID(), kInvalidId);
        return this->SendMsg(t, addr);
    }

    Message* message = this->prepareTaskMessage(t);
    if (RUNTIME_CORE_UNLIKELY(!message))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[SendMsg] prepareMessage failed: MSG_TYPE={}",
                          static_cast<std::int16_t>(T::MSG_TYPE));
        return -1;
    }

    message->setSrcServiceType(this->getTaskType());
    message->setSrcServiceID(this->getTaskID());

    if (RUNTIME_CORE_UNLIKELY(this->sendMessage(message, T::MSG_TYPE) != 0))
    {
        RUNTIME_CORE_RUN_WARNING_LOG("SendMsg failed: MSG_TYPE={} not found in routing table (task={}-{})",
                            static_cast<int>(T::MSG_TYPE), this->getTaskType(), this->getTaskID());
        runtime::destroyEncodedValue(t, message);
        this->deallocateMessage(message);
        return -1;
    }

    return 0;
}

template <typename BASE_TYPE>
template <typename T>
std::int32_t runtime::MessageReactor<BASE_TYPE>::SendSysMsg(T& t, const MessageAddress& rDesAddr) noexcept
{
    SyncMessageRegistry::SyncMessageContext context;

    auto* const reg = SyncMessageRegistry::Instance();
    if (RUNTIME_CORE_UNLIKELY(!reg))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to get sync register instance");
        return -1;
    }

    t.m_sysID = reg->RegSyncMsg(context);
    if (RUNTIME_CORE_UNLIKELY(t.m_sysID == 0))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to register sync message");
        return -1;
    }

    context.Acquire();

    std::int32_t res = this->SendMsg(t, rDesAddr);
    if (RUNTIME_CORE_LIKELY(res == 0))
    {
        const auto waitResult = context.Wait();

        if (RUNTIME_CORE_UNLIKELY(waitResult == SyncMessageRegistry::SyncMessageContext::WaitResult::TIMEOUT))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Sync message timeout ({}s): sysID={}, dest=[{}-{}]",
                              SyncMessageRegistry::SyncMessageContext::getWaitTimeoutSeconds(),
                              t.m_sysID, rDesAddr.getServiceType(), rDesAddr.getServiceID());
            res = -1;
        }
        else if (RUNTIME_CORE_UNLIKELY(!context.isProcessed()))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Sync message not processed: sysID={}, dest=[{}-{}]",
                              t.m_sysID, rDesAddr.getServiceType(), rDesAddr.getServiceID());
            res = -1;
        }
        else
        {
            res = 0;
        }
    }
    else
    {
        RUNTIME_CORE_RUN_ERROR_LOG("SendMsg failed for sync message: sysID={}", t.m_sysID);
    }

    context.Release();
    reg->UnregisterSyncMsg(t.m_sysID);

    return res;
}

template <typename BASE_TYPE>
inline std::int32_t runtime::MessageReactor<BASE_TYPE>::sendMessageByTypeId(Message* message, std::uint16_t type, std::uint16_t id) noexcept
{
    if (id)
    {
        return this->sendMessage(message, type, id);
    }

    return this->sendMessage(message, type);
}

// ============================================================================
// MessageReactor: Message processing (reactor thread wakeup handler)
// ============================================================================

/**
 * @brief Process all queued messages (called when pipe becomes readable - REACTOR THREAD ONLY)
 * 
 * Cross-thread message forwarding flow:
 * 1. Thread A calls reactor->PostMsg(msg)  [OTHER THREAD]
 * 2. PostMsg() enqueues msg + writes to pipe
 * 3. Reactor wakes up (pipe readable event)  [REACTOR THREAD]
 * 4. Reactor calls dequeueMessage()  [THIS FUNCTION]
 * 5. dequeueMessage() drains queue and calls processMessage() for each message
 * 6. Business logic runs in single reactor thread (NO multi-threading concerns)
 * 
 * @tparam SERVICE_TYPE Service reactor type
 * @param service Service reactor instance
 * @note ONLY called by reactor thread in response to pipe-readable event
 */
// ============================================================================
// MessageReactor: Channel handler management (pipe registration)
// ============================================================================

/**
 * @brief Register pipe handler to wake reactor when messages arrive
 * 
 * The pipe read FD is registered with the retained reactor backend. When other threads
 * call PostMsg(), the pipe becomes readable, waking the reactor to process messages.
 * 
 * @return 0 on success, -1 on failure
 * @note Called from OnInit() in reactor thread after base reactor initialized
 */
template <typename BASE_TYPE>
std::int32_t runtime::MessageReactor<BASE_TYPE>::InitChannelHandler() noexcept
{
    // Allocate the retained reactor channel handler for the pipe notifier.
    m_channelHandler = this->AllocateChannelServiceHandler();
    if (RUNTIME_CORE_UNLIKELY(!m_channelHandler))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to allocate pipe handler");
        return -1;
    }

    // Register the pipe read FD with the reactor.
    if (RUNTIME_CORE_UNLIKELY(m_channelHandler->RegisterPipeHandler(*this) != 0))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to register pipe handler, fd={}, errno={}",
                          m_channelHandler->getHandle(), errno);
        delete m_channelHandler;
        m_channelHandler = nullptr;
        return -1;
    }

    return 0;
}

/**
 * @brief Unregister pipe handler during shutdown
 * 
 * Must be called BEFORE BASE_TYPE::OnExit() destroys the base reactor resources.
 * 
 * @note Called from OnExit() in reactor thread
 */
template <typename BASE_TYPE>
void runtime::MessageReactor<BASE_TYPE>::ExitPipeHandler() noexcept
{
    if (RUNTIME_CORE_UNLIKELY(!m_channelHandler))
    {
        return;
    }

    // Unregister the pipe FD from the reactor.
    if (RUNTIME_CORE_LIKELY(m_channelHandler->getHandle() != RUNTIME_CORE_INVALID_HANDLE))
    {
        if (RUNTIME_CORE_UNLIKELY(m_channelHandler->UnregisterPipeHandler(*this) != 0))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to unregister pipe handler, fd={}",
                              m_channelHandler->getHandle());
            // Continue cleanup despite failure
        }

        m_channelHandler->setHandle(RUNTIME_CORE_INVALID_HANDLE);
    }

    delete m_channelHandler;
    m_channelHandler = nullptr;
}

// ============================================================================
// ChannelServiceHandler Implementation
// ============================================================================

template <typename BASE_TYPE>
template <typename SERVICE_TYPE>
runtime::MessageReactor<BASE_TYPE>::ChannelServiceHandler<SERVICE_TYPE>::ChannelServiceHandler(runtime::socket::handle_type h, MessageReactor& reactor, SERVICE_TYPE& svc)
    : BASE_TYPE::ChannelHandler(h), m_reactor(reactor), m_svc(svc) {}

namespace runtime::detail
{
    template <typename Svc>
    auto CallOnIdleImpl(Svc* p, int) noexcept -> decltype(p->OnIdle(), void())
    { p->OnIdle(); }

    template <typename Svc>
    void CallOnIdleImpl(Svc*, long) noexcept {}
} // namespace runtime::detail

template <typename BASE_TYPE>
template <typename SERVICE_TYPE>
void runtime::MessageReactor<BASE_TYPE>::ChannelServiceHandler<SERVICE_TYPE>::HandleInput() noexcept
{
    m_reactor.m_msgChannel.ProcessMessages([this](Message* message) noexcept {
        m_svc.processMessage(message);
        if (RUNTIME_CORE_LIKELY(message != nullptr))
        {
            m_reactor.deallocateMessage(message);
        }
    });
    runtime::detail::CallOnIdleImpl(&m_svc, 0);
}

template <typename BASE_TYPE>
template <typename SERVICE_TYPE>
void runtime::MessageReactor<BASE_TYPE>::ChannelServiceHandler<SERVICE_TYPE>::HandleOutput() noexcept {}

template <typename BASE_TYPE>
template <typename SERVICE_TYPE>
void runtime::MessageReactor<BASE_TYPE>::ChannelServiceHandler<SERVICE_TYPE>::HandleException() noexcept {}
