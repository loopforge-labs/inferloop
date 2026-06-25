// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <ctime>

#include "runtime_core/export.h"
namespace runtime
{
    class RUNTIME_CORE_EXPORT RuntimeTime
    {
    private:
        enum
        {
            RUNTIME_CORE_INIT_YEAR = 2024
        };

    public:
        static time_t InitZeroTime(const bool localTime) noexcept;
        static time_t getGmZeroTime() noexcept;
        static time_t MkTime(const tm& atm) noexcept;
        static std::int32_t getTime_r(tm& result, time_t timep, const time_t zero_timep) noexcept;

    private:
        static void calculate_weekday(tm& result) noexcept;

        static const time_t m_zero_local_time;
        static const time_t m_zero_gm_time;
        static const time_t m_difference_time;
    public:
        static std::int32_t LocalTime_r(tm& result, time_t timep) noexcept;
        static void GmTime_r(tm& result, time_t timep) noexcept;
        static time_t gmtime2localtime(time_t t) noexcept;
        static time_t localtime2gmtime(time_t t_local) noexcept;
        static bool isLeapYear(std::uint16_t year) noexcept;
        // Always available: compute day-of-year, regardless of DST mode
        static std::int32_t DaysOfYear(std::uint16_t year, std::uint8_t month, std::uint8_t day) noexcept;
    };
} // namespace runtime
#include "runtime_core/get_time.inl"
