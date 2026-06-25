// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/log.h"

#include "runtime_core/os/os_last_error.h"
#include "runtime_core/os/os_time.h"
#include <sys/ioctl.h>
#include <linux/fs.h>
#include <sys/time.h>

std::uint64_t runtime::socket::getBootTimeInMillis() noexcept
{
    struct timespec ts_realtime{};
    if (clock_gettime(CLOCK_REALTIME, &ts_realtime) != 0)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Failed to get CLOCK_REALTIME");
        return 0;
    }

    struct timespec ts_boottime{};
    if (clock_gettime(CLOCK_BOOTTIME, &ts_boottime) != 0)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Failed to get CLOCK_BOOTTIME");
        return 0;
    }

    const std::uint64_t current_ms = static_cast<std::uint64_t>(ts_realtime.tv_sec) * 1000ULL + static_cast<std::uint64_t>(ts_realtime.tv_nsec) / 1000000ULL;
    const std::uint64_t uptime_ms = static_cast<std::uint64_t>(ts_boottime.tv_sec) * 1000ULL + static_cast<std::uint64_t>(ts_boottime.tv_nsec) / 1000000ULL;

    return current_ms - uptime_ms;
}

std::uint64_t runtime::socket::getBootTimeInMicroseconds() noexcept
{
    struct timespec ts_realtime{};
    if (clock_gettime(CLOCK_REALTIME, &ts_realtime) != 0)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Failed to get CLOCK_REALTIME");
        return 0;
    }

    struct timespec ts_boottime{};
    if (clock_gettime(CLOCK_BOOTTIME, &ts_boottime) != 0)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Failed to get CLOCK_BOOTTIME");
        return 0;
    }

    const std::uint64_t current_us = static_cast<std::uint64_t>(ts_realtime.tv_sec) * 1000000ULL + static_cast<std::uint64_t>(ts_realtime.tv_nsec) / 1000ULL;
    const std::uint64_t uptime_us = static_cast<std::uint64_t>(ts_boottime.tv_sec) * 1000000ULL + static_cast<std::uint64_t>(ts_boottime.tv_nsec) / 1000ULL;

    return current_us - uptime_us;
}

bool runtime::socket::setSysTime(tm& atm) noexcept
{
    struct timespec ts;

    ts.tv_sec = ::mktime(&atm); // Convert tm to time_t as UTC
    ts.tv_nsec = 0;

    if (clock_settime(CLOCK_REALTIME, &ts) != 0)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Failed to set system time on Linux");

        return false;
    }

    return true;
}

std::int32_t runtime::socket::getTimezoneOffset() noexcept
{
    const std::time_t now = std::time(nullptr);

    std::tm local_tm{};
    localtime_r(&now, &local_tm);

    std::tm utc_tm{};
    gmtime_r(&now, &utc_tm);

    const std::int32_t local_seconds = local_tm.tm_hour * 3600 + local_tm.tm_min * 60 + local_tm.tm_sec;
    const std::int32_t utc_seconds = utc_tm.tm_hour * 3600 + utc_tm.tm_min * 60 + utc_tm.tm_sec;

    std::int32_t offset = local_seconds - utc_seconds;

    const std::int32_t day_diff = local_tm.tm_mday - utc_tm.tm_mday;
    if (day_diff == 1 || day_diff < -1)
    {
        offset += 24 * 3600;
    }
    else if (day_diff == -1 || day_diff > 1)
    {
        offset -= 24 * 3600;
    }

    return offset;
}

std::uint64_t runtime::socket::getCurrentTimeInMicroseconds() noexcept
{
    const auto now = std::chrono::system_clock::now();
    const auto microseconds = std::chrono::duration_cast<std::chrono::microseconds>(now.time_since_epoch()).count();
    return static_cast<std::uint64_t>(microseconds);
}
