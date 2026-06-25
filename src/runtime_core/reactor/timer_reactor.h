// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/log.h"
#include "runtime_core/os/os_def.h"
#include "runtime_core/timer/timer_handler.h"
#include "runtime_core/timer/timer_manager.h"

namespace runtime
{
        /**
         * @brief Service reactor that equips the underlying reactor with timer capabilities
         *
         * This trimmed tree only retains the Linux reactor path.
         *
         * @tparam BASE_TYPE The underlying Linux reactor implementation
         */
    template <typename BASE_TYPE>
    class TimerReactor : public BASE_TYPE
    {
    private:
        class TimerServiceHandler final : public BASE_TYPE::TimerReactorHandler
        {
        public:
            TimerServiceHandler(TimerReactor<BASE_TYPE>& reactor) noexcept;
            ~TimerServiceHandler() noexcept override;

            std::int32_t Open(const uint32_t precisionMillis) noexcept;
            void Close() noexcept;
            void OnTimeout() noexcept override;

        private:
            TimerReactor<BASE_TYPE>& m_timerReactor;
        };

    public:
        TimerReactor() noexcept;
        ~TimerReactor() noexcept override;

        /**
         * @brief Initializes the service reactor (timer manager, base reactor, pipe handler)
         * @return 0 on success, -1 on failure
         * @note If initialization fails, caller MUST invoke OnExit() to clean up partial state
         */
        std::int32_t OnInit() noexcept override;
        std::int32_t OnExit() noexcept override;
        void UseMsTimer() noexcept;
        void OnTimeout() noexcept;

        std::int32_t setTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay) noexcept;
        std::int32_t setTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay, const std::uint32_t timerInterval) noexcept;
        std::int32_t ResetTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay, const std::uint32_t timerInterval) noexcept;

        std::int32_t setMsTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay) noexcept;
        std::int32_t setMsTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay, const std::uint32_t timerInterval) noexcept;
        std::int32_t ResetMsTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay, const std::uint32_t timerInterval) noexcept;

        void CancelTimer(TimerHandler* timerHandler) noexcept;

    private:
        TimerServiceHandler m_timerReactorHandler;
        HierarchicalTimerWheel m_timerManager;
    };
} // namespace runtime

#include "runtime_core/reactor/timer_reactor.inl"
