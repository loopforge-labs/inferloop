// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

inline time_t runtime::RuntimeTime::getGmZeroTime() noexcept
{
    return RuntimeTime::m_zero_gm_time;
}

inline time_t runtime::RuntimeTime::gmtime2localtime(time_t t) noexcept
{
    t += RuntimeTime::m_difference_time;

    return t;
}

inline time_t runtime::RuntimeTime::localtime2gmtime(time_t t_local) noexcept
{
    t_local -= RuntimeTime::m_difference_time;

    return t_local;
}

inline bool runtime::RuntimeTime::isLeapYear(const std::uint16_t year) noexcept
{
    return (year % 4 == 0) && ((year % 100 != 0) || (year % 400 == 0));
}
