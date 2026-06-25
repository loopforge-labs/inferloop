// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <unistd.h>

#include "runtime_core/log.h"
#include "runtime_core/os/os_socket.h"

namespace runtime
{
    /// @brief Linux timerfd-based timer handler for retained Linux reactors
    /// /// Template parameter REACTOR must provide:
    /// - ServiceHandler: Base handler type
    /// - RegisterHandler(handler, mask): Register for events
    /// - UnregisterHandler(handler, mask): Unregister from events
    /// /// Usage:
    /// 1. Derive from this class and implement OnTimeout()
    /// 2. Call CreateTimerHandle() to create timerfd
    /// 3. Call RegisterTimerHandler() to start monitoring
    /// 4. OnTimeout() will be called for each timer expiration
    /// 5. Call UnregisterTimerHandler() and CloseTimerHandle() to cleanup
    /// /// @tparam REACTOR Reactor type exposing the retained reactor interface
    template <typename REACTOR>
    class LinuxTimerReactorHandler : public REACTOR::ServiceHandler
    {
    public:
        explicit LinuxTimerReactorHandler(REACTOR& reactor) noexcept;

        /// @brief Handle timerfd read event (timer expired)
        void HandleInput() noexcept override;

        /// @brief Handle output event (not used for timerfd)
        void HandleOutput() noexcept override;

        /// @brief Handle exception event (not used for timerfd)
        void HandleException() noexcept override;

        /// @brief Timer expiration callback (pure virtual)
        /// @note Called once for each expiration count
        virtual void OnTimeout() noexcept = 0;

        /// @brief Register this handler with reactor for read events
        /// @return 0 on success, -1 on failure
        std::int32_t RegisterTimerHandler() noexcept;

        /// @brief Unregister this handler from reactor
        /// @return 0 on success, -1 on failure
        std::int32_t UnregisterTimerHandler() noexcept;

    protected:
        /// @brief Create timerfd handle with specified precision
        /// @param precisionMillis Timer precision in milliseconds
        /// @return Valid handle on success, RUNTIME_CORE_INVALID_HANDLE on failure
        runtime::socket::handle_type CreateTimerHandle(std::uint32_t precisionMillis) noexcept;

        /// @brief Close timerfd handle
        /// @param h Handle to close
        void CloseTimerHandle(runtime::socket::handle_type h) noexcept;
    
    private:
        REACTOR& m_reactor;  // Reference to owning reactor
    };
} // namespace runtime

#include "runtime_core/reactor/linux_timer_reactor_handler.inl"
