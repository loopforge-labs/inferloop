// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

inline void runtime::socket::Sleep(std::uint32_t seconds) noexcept
{
    std::this_thread::sleep_for(std::chrono::seconds(seconds));
}

inline void runtime::socket::Msleep(std::uint32_t millisecond) noexcept
{
    std::this_thread::sleep_for(std::chrono::milliseconds(millisecond));
}

inline time_t runtime::socket::timegm(struct tm* tm) noexcept
{
    if (tm == nullptr)
    {
        return static_cast<time_t>(-1);
    }

    return ::timegm(tm);
}

inline void runtime::socket::GmTime_r(tm& result, time_t timep) noexcept
{
    ::gmtime_r(&timep, &result);
}

inline void runtime::socket::LocalTime_r(tm& result, time_t timep) noexcept
{
    ::localtime_r(&timep, &result);
}
