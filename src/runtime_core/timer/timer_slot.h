// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstdint>

#include "runtime_core/timer/timer_handler.h"
#include "runtime_core/timer/timer_handler_node.h" // TimerHandlerNode

namespace runtime
{
    class HierarchicalTimerWheel;

    /**
     * @class TimerSlot
     * @brief Represents a single slot in the retained single-layer timer wheel.
     */
    class TimerSlot
    {
    public:
        /**
         * @brief Default constructor
         */
        TimerSlot() noexcept;

        // Disable copy operations to prevent resource management issues
        TimerSlot(const TimerSlot& other) = delete;
        TimerSlot& operator=(const TimerSlot& other) = delete;

        /**
         * @brief Initialize the timer slot
         * @param hierarchicalTimerWheel Pointer to the parent hierarchical timer wheel
         */
        void Init(HierarchicalTimerWheel* hierarchicalTimerWheel) noexcept;

        /**
         * @brief Clean up resources used by the timer slot
         */
        void Exit() noexcept;

        /**
         * @brief Process all timer handlers in this slot
         *
         * This method is called when the slot's time has arrived. It processes all
         * timer handlers in the slot, triggering one-time timers and rescheduling
         * periodic timers.
         */
        void Expire() noexcept;

        /**
         * @brief Add a timer handler wrapper to this slot
         * @param wrapper Pointer to the timer handler wrapper to add
         */
        void AddTimer(TimerHandlerNode* wrapper) noexcept;

        /**
         * @brief Set a timer handler in this slot
         * @param timerHandler Pointer to the timer handler to set
         * @return 0 on success, error code on failure
         */
        std::int32_t setTimer(TimerHandler* timerHandler) noexcept;

        /**
         * @brief Cancel a timer handler in this slot
         * @param timerHandler Pointer to the timer handler to cancel
         */
        void CancelTimer(TimerHandler* timerHandler) noexcept;

        /**
         * @brief Check if this slot has no timers
         * @return true if the slot is empty, false otherwise
         */
        bool isEmpty() const noexcept;

        bool isDuringExpire() const noexcept;

    private:
        class TimerHandlerNodeQueue
        {
        public:
            TimerHandlerNodeQueue() noexcept;

            [[nodiscard]] bool isEmpty() const noexcept;
            void PushBack(TimerHandlerNode* node) noexcept;
            TimerHandlerNode* PopFront() noexcept;
            void Erase(TimerHandlerNode* node) noexcept;

        private:
            TimerHandlerNode* m_front;
            TimerHandlerNode* m_back;
        };

        static void ClearHandlerState(TimerHandler* timerHandler) noexcept;
        void FlushDeferredNodes(TimerHandlerNode*& head) noexcept;

        bool m_duringExpire;
        HierarchicalTimerWheel* m_hierarchicalTimerWheel;
        TimerHandlerNodeQueue m_queTimerHandlerNode;
        TimerHandlerNode* m_deferredTimerHandlerNode;
        TimerHandlerNode* m_newTimerHandlerNode;
    };
} // namespace runtime
#include "runtime_core/timer/timer_slot.inl"
