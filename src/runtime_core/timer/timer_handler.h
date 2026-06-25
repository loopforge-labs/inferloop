// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstdint>

#include "runtime_core/export.h"

namespace runtime
{
    class TimerSlot;
    class TimerHandlerNode;

    /**
     * @class TimerHandler
     * @brief Base class for timer event handlers used with the timer wheel.
     *
     * Derived classes must implement the OnTimer() method to define the action
     * to be performed when the timer expires.
     */
    class RUNTIME_CORE_EXPORT TimerHandler
    {
        // Friend declarations for internal timer wheel implementation
        friend class HierarchicalTimerWheel;
        friend class TimerSlot;
        friend class TimerHandlerNode;

    public:
        /**
         * @brief Default constructor.
         * Initializes timer interval, expiration tick, and internal pointers.
         */
        TimerHandler() noexcept;

        /**
         * @brief Virtual destructor with automatic timer cancellation (RAII).
         * If the timer is still active, it will be canceled automatically.
         * @note Asserts that the timer is successfully canceled after cleanup.
         */
        virtual ~TimerHandler() noexcept;

        /**
         * @brief Checks if the timer handler is currently valid (i.e., managed by a timer slot).
         * @return True if the timer is valid, false otherwise.
         */
        bool isValidTimerHandler() const noexcept;

        /**
         * @brief Checks if the timer handler is currently invalid (i.e., not managed by any timer slot).
         * @return True if the timer is invalid, false otherwise.
         */
        bool isInvalidTimerHandler() const noexcept;

        /**
         * @brief Cancels the timer.
         * If the timer is active in a slot, it will be removed.
         */
        void CancelTimer() noexcept;

        /**
         * @brief Pure virtual method called when the timer expires.
         * Derived classes must implement this to perform timer-specific actions.
         */
        virtual void OnTimer() noexcept = 0;

    private:
        std::uint32_t m_timerInterval;      ///< Re-arm interval in wheel ticks. 0 for one-shot timer.
        std::uint32_t m_cycleNum;           ///< Remaining full-wheel rotations before firing.
        TimerSlot* m_timerSlot;             ///< Owning slot while the timer is active.
        TimerHandlerNode* m_timerHandlerNode; ///< Wrapper node in the owning slot.
    };
} // namespace runtime
#include "runtime_core/timer/timer_handler.inl"
