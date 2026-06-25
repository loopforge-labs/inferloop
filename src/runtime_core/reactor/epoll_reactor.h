// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

/**
 * @file linux_reactor.h
 * @brief Linux-specific implementation of the reactor pattern using epoll
 */
#pragma once

#include "runtime_core/export.h"
#include "runtime_core/reactor/reactor_handler.h"
#include "runtime_core/task.h"
#include "runtime_core/connection/connector/socket_tcp_connector.h"
#include "runtime_core/connection/acceptor/socket_tcp_acceptor.h"
#include "runtime_core/reactor/event_fd_notifier.h"
#include "runtime_core/reactor/linux_timer_reactor_handler.h"
#include "runtime_core/timer/timer_handler.h"
#include "runtime_core/utils/bit_utils.h"

namespace runtime
{
    class RUNTIME_CORE_EXPORT EpollReactor : public Task
    {
    public:
        using NotifierType = EventFdNotifier;
        // TCP-only connector/acceptor aliases retained for the InferLoop open-source tree.
        using TcpConnector = SioTcpConnector<EpollReactor>;
        using TcpAcceptor = SioTcpAcceptor<EpollReactor>;
        template <typename SERVICE_TYPE>
        using TcpConnectorT = SioTcpConnector<SERVICE_TYPE>;
        template <typename SERVICE_TYPE>
        using TcpAcceptorT = SioTcpAcceptor<SERVICE_TYPE>;
        class EpollHandler;

    private:
        /**
         * @brief Wrapper class for managing handler lifecycle with deferred deletion
         * 
         * This wrapper enables safe handler cleanup in the epoll event loop to prevent
         * Use-After-Free (UAF) bugs when handlers are unregistered during event processing.
         * 
         * Deferred Deletion Protocol:
         * ──────────────────────────
         * 1. Handler registration: Wrapper is created and m_handler points to the handler
         * 2. Event arrives: epoll_wait returns event with wrapper in ev.data.ptr
         * 3. Handler unregisters (e.g., in HandleInput → Close):
         *    - UnregisterHandler(DEL) sets m_handler = nullptr
         *    - Wrapper is added to m_reclaimHandlerWrapper linked list
         *    - Handler may self-delete via 'delete this'
         * 4. Same epoll_wait iteration processes more events:
         *    - if (!wrapper->m_handler) continue;  // Safely skip stale events
         * 5. After epoll_wait returns, ClearHandlerWrapper() deletes all wrappers in the list
         * 
         * Why This Works:
         * ──────────────
         * - epoll_wait returns a snapshot of events that occurred
         * - Multiple events for the same fd may be queued in one epoll_wait call
         * - If handler unregisters in HandleInput, HandleOutput might still be queued
         * - By nulling m_handler but keeping the wrapper, we can safely detect and skip
         * 
         * Memory Ownership:
         * ────────────────
         * - Wrapper owns: itself (allocated from reactor's memory pool)
         * - Wrapper does NOT own: the handler (handler manages its own lifetime)
         * - Handler must call UnregisterHandler before deletion (either explicit or via 'delete this')
         * 
         * @note This is a critical safety mechanism in the reactor pattern
         */
        class EpollHandlerWrapper
        {
        public:
            explicit EpollHandlerWrapper(EpollHandler* handler) noexcept;
            ~EpollHandlerWrapper() = default;

            EpollHandlerWrapper(const EpollHandlerWrapper&) = delete;
            EpollHandlerWrapper& operator=(const EpollHandlerWrapper&) = delete;
            
            EpollHandler* m_handler;  ///< Handler pointer, nullptr if unregistered (deferred deletion)
            EpollHandlerWrapper* m_next;  ///< Next wrapper in reclaim list (singly-linked list)
        };

    public:
        /**
         * @brief Base class for epoll-based event handlers
         */
        class RUNTIME_CORE_EXPORT EpollHandler : public ReactorHandler
        {
        public:
            EpollHandler() noexcept;
            explicit EpollHandler(runtime::socket::handle_type handle) noexcept;
            explicit EpollHandler(runtime::socket::SocketView socket) noexcept;
            ~EpollHandler() noexcept override;

            virtual void HandleInput() noexcept = 0;
            virtual void HandleOutput() noexcept = 0;
            virtual void HandleException() noexcept = 0;

            EpollHandlerWrapper* getHandlerWrapper() noexcept;
            void setHandlerWrapper(EpollHandlerWrapper* handlerWrapper) noexcept;

        private:
            EpollHandlerWrapper* m_handlerWrapper;
        };

        // Type aliases
        using ServiceHandler = EpollHandler;
        using TimerReactorHandler = LinuxTimerReactorHandler<EpollReactor>;
        using ReactorHandlerPtr = EpollHandler*;

        /**
         * @brief Handler for pipe-based notifications
         */
        class RUNTIME_CORE_EXPORT ChannelHandler : public EpollHandler
        {
        public:
            ChannelHandler() noexcept;
            explicit ChannelHandler(runtime::socket::handle_type handle) noexcept;
            ~ChannelHandler() override = default;

            std::int32_t RegisterPipeHandler(EpollReactor& reactor) noexcept;
            std::int32_t UnregisterPipeHandler(EpollReactor& reactor) noexcept;
        };

    private:
        /**
         * Platform-specific constants for resource limits and timing
         */
#if defined(_ANDROID_PLATFORM_)
        static constexpr std::int32_t K_MAX_FDS = 16;
        static constexpr std::int32_t K_GARBAGE_COLLECT_TIME_INTERVAL = 10; // Increased interval for Android
#elif defined(_ARM_LINUX_PLATFORM_)
        static constexpr std::int32_t K_MAX_FDS = 64;
        static constexpr std::int32_t K_GARBAGE_COLLECT_TIME_INTERVAL = 8;
#else
        static constexpr std::int32_t K_MAX_FDS = 1024;
        static constexpr std::int32_t K_GARBAGE_COLLECT_TIME_INTERVAL = 6;
#endif

    public:
        EpollReactor() noexcept;
        ~EpollReactor() noexcept override;

        EpollReactor(const EpollReactor& other) = delete;
        EpollReactor& operator=(const EpollReactor& other) = delete;

        std::int32_t RegisterPipeHandler(ReactorHandlerPtr serviceHandler) noexcept;
        std::int32_t RegisterHandler(ReactorHandlerPtr serviceHandler, runtime::socket::react_mask_t mask) noexcept;
        std::int32_t UnregisterHandler(ReactorHandlerPtr serviceHandler, runtime::socket::react_mask_t mask) noexcept;

    protected:
        std::int32_t OnInit() noexcept override;
        std::int32_t OnExit() noexcept override;
        void OnRun() noexcept final;

    private:
        static std::uint32_t getEvent(runtime::socket::react_mask_t mask) noexcept;
        void PushHandlerWrapper(EpollHandlerWrapper* handlerWrapper) noexcept;
        void ClearHandlerWrapper() noexcept;

        int m_poll_fd;                                           // epoll file descriptor
        std::int32_t m_maxFds;                                   // maximum number of file descriptors
        EpollHandlerWrapper* m_reclaimHandlerWrapper; // linked list of wrappers to be reclaimed
        struct epoll_event* m_events;                           // array of epoll events
    };
} // namespace runtime

#include "runtime_core/reactor/epoll_reactor.inl"
