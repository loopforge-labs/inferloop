// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/timer/timer_handler.h"

namespace runtime
{
    /**
     * @class TaskTimerHandler
     * @brief Adapter to connect task objects with the multi-tier timer wheel system.
     *
     * This template class adapts a task object to the TimerHandler interface,
     * enabling seamless integration with the hierarchical timer wheel system.
     *
     * @tparam TASK Task type that must provide the following interface:
     *              - void OnTimeout(TaskTimerHandler<TASK>* handler) noexcept
     *              - int32_t setTimer(TaskTimerHandler<TASK>* handler, uint32_t delay) noexcept
     *              - int32_t setTimer(TaskTimerHandler<TASK>* handler, uint32_t delay, uint32_t interval) noexcept
     *
     * @warning LIFETIME REQUIREMENT: The task object must outlive this timer handler.
     *          This class holds a reference to the task object (no ownership).
     *          Ensure proper lifetime management to avoid dangling references.
     *
     * @note Typical usage pattern (task contains handler as member):
     * @code
     * class MyTask {
     *     TaskTimerHandler<MyTask> m_timerHandler;
     * public:
     *     MyTask() : m_timerHandler(*this) {}
     *     void OnTimeout(TaskTimerHandler<MyTask>* handler) noexcept { ... }
     *     int32_t setTimer(TaskTimerHandler<MyTask>* handler, uint32_t delay) noexcept {
     *         return g_timerWheel.setMsTimer(handler, delay);
     *     }
     * };
     * @endcode
     */
    template <typename TASK>
    class TaskTimerHandler final : public TimerHandler
    {
    public:
        /**
         * @brief Constructor
         * @param rTask Reference to the task object (must outlive this handler)
         */
        explicit TaskTimerHandler(TASK& rTask) noexcept;

        /**
         * @brief Timer callback invoked when the timer expires
         * @note Delegates to TASK::OnTimeout(this)
         */
        void OnTimer() noexcept override;

        /**
         * @brief Helper to set a one-time timer via the task object
         * @param initialDelay Delay in milliseconds
         * @return 0 on success, error code on failure
         * @note Delegates to TASK::setTimer(this, initialDelay)
         */
        std::int32_t setTimer(const std::uint32_t initialDelay) noexcept;

        /**
         * @brief Helper to set a periodic timer via the task object
         * @param initialDelay Initial delay in milliseconds
         * @param timerInterval Interval in milliseconds
         * @return 0 on success, error code on failure
         * @note Delegates to TASK::setTimer(this, initialDelay, timerInterval)
         */
        std::int32_t setTimer(const std::uint32_t initialDelay, const std::uint32_t timerInterval) noexcept;

    private:
        TASK& m_rTask;  ///< Reference to the task object (caller ensures lifetime)
    };
} // namespace runtime
#include "runtime_core/timer/task_timer_handler.inl"