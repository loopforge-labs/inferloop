// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <atomic>
#include <cstdint>

/**
 * @file timer_comm_def.h
 * @brief Common definitions and utilities for the timer system
 */
namespace runtime
{
    /**
     * @brief Compile-time calculation of log2 for power-of-2 values
     * @tparam N The input value, must be a power of 2
     */
    template <std::uint32_t N>
    struct ConstexprLog2
    {
        static_assert((N & (N - 1)) == 0, "N must be a power of 2");
        static constexpr std::uint32_t value = 1 + ConstexprLog2<(N >> 1)>::value;
    };

    /**
     * @brief Base case specialization for log2 calculation
     */
    template <>
    struct ConstexprLog2<1>
    {
        static constexpr std::uint32_t value = 0;
    };

    /**
     * @brief Base time unit for millisecond timer tiers (in milliseconds)
     */
    static constexpr std::uint32_t MS_TIER_UNIT = 40;

    /**
     * @brief Number of millisecond units in one second
     * 1000ms / 40ms = 25 units
     */
    static constexpr std::uint32_t SECOND_MS_TIER_UNIT_NUM = 25;

    /**
     * @brief Runtime ms-timer tick unit (in milliseconds).
     *
     * In ms-timer mode, Reactor uses a timerfd/OS timer that ticks every `ms_timer_unit` ms
     * (configured via `sys_param/ms_timer_unit`, defaulting to MS_TIER_UNIT).
     *
     * Timer managers operate in "tick" units. Therefore, converting second-based APIs
     * (setTimer in seconds) to tick counts must depend on this runtime unit.
     */
    inline std::atomic<std::uint32_t> g_ms_timer_unit_ms{MS_TIER_UNIT};

    inline void setMsTimerUnitMs(std::uint32_t unitMs) noexcept
    {
        if (unitMs == 0)
        {
            unitMs = MS_TIER_UNIT;
        }
        g_ms_timer_unit_ms.store(unitMs, std::memory_order_relaxed);
    }

    [[nodiscard]] inline std::uint32_t getMsTimerUnitMs() noexcept
    {
        return g_ms_timer_unit_ms.load(std::memory_order_relaxed);
    }

    /**
     * @brief Convert seconds to ms-tier "ticks" (ceil division to avoid firing early).
     */
    [[nodiscard]] inline std::uint64_t SecondsToMsTicksCeil(std::uint32_t seconds) noexcept
    {
        const std::uint64_t unitMs = static_cast<std::uint64_t>(getMsTimerUnitMs());
        if (unitMs == 0)
        {
            return 0;
        }

        const std::uint64_t totalMs = static_cast<std::uint64_t>(seconds) * 1000ULL;
        return (totalMs + unitMs - 1ULL) / unitMs;
    }

} // namespace runtime
