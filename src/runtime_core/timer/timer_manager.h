// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/export.h"

#include "runtime_core/log.h"
#include "runtime_core/timer/timer_comm_def.h"
#include "runtime_core/timer/timer_handler_node.h" // TimerHandlerNode
#include "runtime_core/timer/timer_slot.h"

namespace runtime
{
    /**
     * @class HierarchicalTimerWheel
     * @brief Retained timer manager implementation.
     *
     * The open-source tree keeps a single-layer wheel while preserving the
     * historical `HierarchicalTimerWheel` API so upstream reactor/service code
     * does not need to change.
     */
    class RUNTIME_CORE_EXPORT HierarchicalTimerWheel
    {
        static constexpr std::uint32_t WHEEL_SLOTS = 64U;
        static constexpr std::uint32_t WHEEL_SLOTS1 = WHEEL_SLOTS - 1U;
        static constexpr std::uint32_t WHEEL_SHIFT = ConstexprLog2<WHEEL_SLOTS>::value;

    public:
        explicit HierarchicalTimerWheel() noexcept;
        ~HierarchicalTimerWheel() noexcept;

        HierarchicalTimerWheel(const HierarchicalTimerWheel&) = delete;
        HierarchicalTimerWheel& operator=(const HierarchicalTimerWheel&) = delete;

        [[nodiscard]] std::int32_t Init() noexcept;
        void Exit() noexcept;
        void Tick() noexcept;
        void UseMsTimer() noexcept;
        bool isUseMsTimer() const noexcept;
        bool isEmpty() const noexcept;
        [[nodiscard]] std::int32_t setTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay) noexcept;
        [[nodiscard]] std::int32_t setTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay, const std::uint32_t timerInterval) noexcept;
        [[nodiscard]] std::int32_t ResetTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay, const std::uint32_t timerInterval) noexcept;
        [[nodiscard]] std::int32_t setMsTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay) noexcept;
        [[nodiscard]] std::int32_t setMsTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay, const std::uint32_t timerInterval) noexcept;
        [[nodiscard]] std::int32_t ResetMsTimer(TimerHandler* timerHandler, const std::uint32_t initialDelay, const std::uint32_t timerInterval) noexcept;
        static void CancelTimer(TimerHandler* timerHandler) noexcept;

    private:
        friend class TimerSlot;

        void ComputeSchedulePosition(std::uint32_t delayTicks,
                                     std::uint32_t& slotOffset,
                                     std::uint32_t& cycleNum) const noexcept;
        [[nodiscard]] std::int32_t setMsTimerImpl(TimerHandler* timerHandler, const std::uint32_t delayTicks) noexcept;
        void setMsTimerImpl(TimerHandlerNode* timerHandlerWrapper, const std::uint32_t delayTicks) noexcept;

        bool m_useMsTimer;
        std::uint32_t m_curSlot;
        TimerSlot m_aryTimerSlot[WHEEL_SLOTS];
    };
} // namespace runtime
#include "runtime_core/timer/timer_manager.inl"
