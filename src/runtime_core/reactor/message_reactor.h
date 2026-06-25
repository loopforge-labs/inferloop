// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

/**
 * @file message_reactor.h
 * @brief Message reactor: adds message queue and cross-thread message forwarding to base reactors
 */
#pragma once

#include <cerrno>
#include <exception>
#include <list>
#include <optional>
#include <unordered_map>

#include "runtime_core/dispatcher/type_task.h"
#include "runtime_core/msg_channel/thread_mutex_msg_queue_channel.h"
#include "runtime_core/log.h"
#include "runtime_core/task.h"
#include "runtime_core/app_manager.h"
#include "runtime_core/dispatcher/dispatcher_center.h"
#include "runtime_core/mutex/null_mutex.h"
#include "runtime_core/outbound_message.h"
#include "runtime_core/sync_msg_register.h"

#ifndef RUNTIME_CORE_NOINLINE
#define RUNTIME_CORE_NOINLINE [[gnu::noinline]]
#endif

namespace runtime
{
    /// @brief Message reactor: wraps the base reactor with a message queue
    /// @tparam BASE_TYPE Base reactor type providing the event loop
    /// /// Key responsibilities:
    /// 1. Cross-thread message forwarding: other threads post messages to queue, reactor thread processes them
    /// 2. Message queue management: pipe-based notification + thread-mutex queue
    /// 3. Message routing: local dispatcher -> global dispatcher fallback
    /// 4. Upper layer abstraction: business logic runs in single reactor thread (no concurrency concerns)
    template <typename BASE_TYPE>
    class MessageReactor : public BASE_TYPE
    {
    public:
        // Tag for compile-time type checking (identifies this class as a Reactor)
        using ReactorTag = void;
        using MessagePtr = typename BASE_TYPE::MessagePtr;

    public:
        ~MessageReactor() noexcept override;

        // Define the template class expected by BIND_RUNTIME_MSG macro
        template <typename SERVICE_TYPE>
        class ChannelServiceHandler final : public BASE_TYPE::ChannelHandler
        {
        public:
            ChannelServiceHandler(runtime::socket::handle_type h, MessageReactor& reactor, SERVICE_TYPE& svc);

            void HandleInput() noexcept override;
            void HandleOutput() noexcept override;
            void HandleException() noexcept override;

        private:
            MessageReactor& m_reactor;
            SERVICE_TYPE& m_svc;
        };

        /// @brief Post message to this reactor's queue (cross-thread safe)
        /// @param message Message to post (caller transfers ownership on success)
        /// @return 0 on success, -1 if queue is full
        /// @note Cross-thread enqueue entry point; suitable for callback threads (e.g. CUDA host callback)
        std::int32_t PostMsg(Message* message) noexcept override;
        
        std::int32_t Init() noexcept override;

        /**
         * @brief Sync local routing cache from global dispatcher center.
         *
         * This is intentionally located in MessageReactor (message dispatch layer),
         * not in Task (thread/lifecycle layer).
         */
        void Sync() noexcept;

        /**
         * @brief Default task-level message processing for reactors.
         *
         * Handles DispatchInfoChangedNotification (local routing cache refresh) and then
         * delegates the rest to BASE_TYPE::processMessage.
         */
        void processMessage(MessagePtr message) noexcept;

        /**
         * @brief Get the message types this reactor wants to subscribe to.
         *
         * This is a message-dispatch layer API (not a task lifecycle API). Concrete reactors
         * typically generate an override via BIND_RUNTIME_MSG / FWD_RUNTIME_MSG.
         */
        virtual void getSubMsgTypeList(std::list<std::uint16_t>& msgTypeList) noexcept;

        // Message routing: local dispatcher (fast path) -> global dispatcher (fallback)
        [[nodiscard]] std::int32_t sendMessage(Message* message, std::uint16_t type, std::uint16_t id) noexcept;
        [[nodiscard]] std::int32_t sendMessage(Message* message, std::uint16_t type) noexcept;

        // High-level message sending API
        template <typename T>
        [[nodiscard]] std::int32_t SendSysMsg(T& t, const MessageAddress& rDesAddr) noexcept;

        template <typename T>
        [[nodiscard]] std::int32_t SendMsg(T& t, const MessageAddress& rDesAddr, std::uint16_t srcType, std::uint16_t srcID) noexcept;

        template <typename T>
        [[nodiscard]] inline std::int32_t SendMsg(T& t, const MessageAddress& rDesAddr) noexcept;

        template <typename T>
        [[nodiscard]] std::int32_t SendMsg(T& t) noexcept;

        // Message memory management: pool-based or standard allocator
        inline Message* allocateMessage(std::uint32_t size) noexcept;
        inline void deallocateMessage(Message* message) noexcept;

        template <typename T>
        [[nodiscard]] Message* prepareTaskMessage(T& t) noexcept;

    protected:
        using local_type_task_type = TaskBucket<RuntimeNullMutex>;
        using local_type_id_task_map_type = std::unordered_map<TypeIdPair, TaskInterface*>;
        using local_type_task_map_type = std::unordered_map<std::uint16_t, local_type_task_type>;
        using local_msg_map_type = std::unordered_map<std::uint16_t, TypeIdPair>;

        /// @brief Allocate channel handler for message queue notification (must be implemented by derived class)
        /// @return Allocated handler or nullptr on failure
        virtual typename BASE_TYPE::ChannelHandler* AllocateChannelServiceHandler() noexcept = 0;

        std::int32_t OnInit() noexcept override;
        std::int32_t OnExit() noexcept override;
        runtime::socket::handle_type getChannelHandler() const noexcept;


        inline std::int32_t sendMessageByTypeId(Message* message, std::uint16_t type, std::uint16_t id) noexcept;
        std::int32_t sendMessage(Message* message, const MessageAddress& rDesAddr) noexcept;
        
        // Cold path: global dispatcher fallback (noinline for I-cache optimization)
        RUNTIME_CORE_NOINLINE std::int32_t sendMessageByTypeIdFallback(Message* message, std::uint16_t type, std::uint16_t id) noexcept;
        RUNTIME_CORE_NOINLINE std::int32_t sendMessageByTypeFallback(Message* message, std::uint16_t type) noexcept;

        std::int32_t InitChannelHandler() noexcept;
        void ExitPipeHandler() noexcept;
        void drainQueuedMessages(MessagePtr& msg) noexcept;

        template <typename Callback>
        void processQueuedMessages(Callback&& callback) noexcept;

        void SubscribeMsgTypeList() noexcept;
        void syncLocalDispatchCache() noexcept;
        void clearLocalDispatchCache() noexcept;
        [[nodiscard]] std::optional<TypeIdPair> getNodeTaskPair(std::uint16_t msgType) const noexcept;
        [[nodiscard]] std::int32_t sendLocalByTypeId(Message* message, std::uint16_t type, std::uint16_t id) noexcept;
        [[nodiscard]] std::int32_t sendLocalByType(Message* message, std::uint16_t type) noexcept;
        
        typename BASE_TYPE::ChannelHandler* m_channelHandler{};  // Pipe read handler (wakes reactor on new messages)
        ThreadMutexQueueChannel<typename BASE_TYPE::NotifierType> m_msgChannel;  // Cross-thread message queue (pipe + queue)

        // Per-reactor routing cache (hot path): msg_type -> (node_type, task_type)
        local_type_id_task_map_type m_localIdTaskMap;
        local_type_task_map_type m_localTypeTaskMap;
        local_msg_map_type m_localMsgTypeMap;
    };
} // namespace runtime

#include "runtime_core/reactor/message_reactor.inl"
