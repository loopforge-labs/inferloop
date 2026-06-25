// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <chrono>
#include <thread>

#include "runtime_core/export.h"


#include "runtime_core/os/os_def.h"

namespace runtime::socket
{
    [[nodiscard]] inline std::uint64_t SteadyClockUs() noexcept
    {
        return static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count());
    }

    // Suspends the current thread for the requested number of seconds.
    void Sleep(std::uint32_t seconds) noexcept;

    // Suspends the current thread for the requested number of milliseconds.
    void Msleep(std::uint32_t millisecond) noexcept;

    // Converts a UTC tm structure into time_t.
    [[nodiscard]] RUNTIME_CORE_OS_INLINE time_t timegm(tm* tm) noexcept;

    // Returns the boot timestamp in Unix milliseconds.
    [[nodiscard]] RUNTIME_CORE_EXPORT std::uint64_t getBootTimeInMillis() noexcept;

    // Returns the boot timestamp in Unix microseconds.
    [[nodiscard]] RUNTIME_CORE_EXPORT std::uint64_t getBootTimeInMicroseconds() noexcept;

    // Returns the local UTC offset in seconds.
    [[nodiscard]] RUNTIME_CORE_EXPORT std::int32_t getTimezoneOffset() noexcept;

    // Sets the system clock from a local tm structure.
    RUNTIME_CORE_EXPORT bool setSysTime(tm& atm) noexcept;

    // Returns the current Unix timestamp in microseconds.
    [[nodiscard]] RUNTIME_CORE_EXPORT std::uint64_t getCurrentTimeInMicroseconds() noexcept;

    // Converts time_t into a UTC tm structure.
    void GmTime_r(tm& result, time_t timep) noexcept;

    // Converts time_t into a local-time tm structure.
    void LocalTime_r(tm& result, time_t timep) noexcept;
} // namespace runtime::socket

#include "runtime_core/os/os_time.inl"
