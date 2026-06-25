// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"
#include "runtime_core/get_time.h"
#include "runtime_core/os/os_time.h"

namespace
{
    constexpr std::uint16_t g_mon_yday[2][13] = {{0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365}, {0, 31, 60, 91, 121, 152, 182, 213, 244, 274, 305, 335, 366}};
}

const time_t runtime::RuntimeTime::m_zero_local_time = runtime::RuntimeTime::InitZeroTime(true);
const time_t runtime::RuntimeTime::m_zero_gm_time = runtime::RuntimeTime::InitZeroTime(false);
const time_t runtime::RuntimeTime::m_difference_time = runtime::RuntimeTime::InitZeroTime(false) - runtime::RuntimeTime::InitZeroTime(true);

time_t runtime::RuntimeTime::InitZeroTime(const bool localTime) noexcept
{
    tm tmZero = {};

    tmZero.tm_year = runtime::RuntimeTime::RUNTIME_CORE_INIT_YEAR - 1900; // Set the year (adjusting for tm structure starting from 1900)
    tmZero.tm_mon = 0;                                       // Set the month to January (0-based index)
    tmZero.tm_mday = 1;                                      // Set the day to the 1st
    tmZero.tm_hour = 0;                                      // Set the time to 00:00 (midnight)
    tmZero.tm_min = 0;                                       // Set minutes to 00
    tmZero.tm_sec = 0;                                       // Set seconds to 00
    tmZero.tm_isdst = 0;                                     // Manually set DST flag to 0 (ignore daylight saving time)

    // Compute the time_t value for the local time
    const time_t tLocal = ::mktime(&tmZero);

    // If local time is requested, return the result from mktime
    if (localTime)
    {
        return tLocal;
    }
    else
    {
        // If GMT time is requested, interpret broken-down time as UTC
        // to avoid double timezone application.
        return runtime::socket::timegm(&tmZero);
    }
}

// Convert time_t to local time
std::int32_t runtime::RuntimeTime::LocalTime_r(tm& result, time_t timep) noexcept
{
    // If the time is greater than the zero local time, call getTime_r
    if (timep > runtime::RuntimeTime::m_zero_local_time)
    {
        return runtime::RuntimeTime::getTime_r(result, timep, runtime::RuntimeTime::m_zero_local_time);
    }
    else
    {
        // Linux platform, use localtime_r for thread-safe conversion.
        ::localtime_r(&timep, &result);
        return 0;
    }
}

// Convert time_t to GMT (Greenwich Mean Time)
// Note: Custom getTime_r implementation for GMT is not used here because
// m_zero_gm_time initialization relies on system functions (timegm/mktime),
// which creates a circular dependency. Using system gmtime_r is safer.
void runtime::RuntimeTime::GmTime_r(tm& result, time_t timep) noexcept
{
    // Linux platform, use gmtime_r for thread-safe conversion.
    ::gmtime_r(&timep, &result);
}

std::int32_t runtime::RuntimeTime::getTime_r(tm& result, time_t timep, const time_t zero_timep) noexcept
{
    // Adjust time to the number of seconds since zero_timep
    timep -= zero_timep;

    // Calculate seconds, minutes, and hours
    result.tm_sec = static_cast<std::int32_t>(timep % 60);
    timep /= 60;
    result.tm_min = static_cast<std::int32_t>(timep % 60);
    timep /= 60;
    result.tm_hour = static_cast<std::int32_t>(timep % 24);
    timep /= 24;

    // Calculate year more efficiently
    // Each 4-year cycle has 1461 days (365*4 + 1 leap day)
    // Start from a baseline year
    std::uint16_t year = runtime::RuntimeTime::RUNTIME_CORE_INIT_YEAR;

    // Process remaining years one by one
    // Set an upper limit to prevent infinite loops
    // Increased from 400 to 1000 to cover wider time range 
    constexpr int MAX_YEAR_ITERATIONS = 1000;
    int iterations = 0;

    while (iterations < MAX_YEAR_ITERATIONS)
    {
        // Common year has 365 days, leap year has 366
        const std::uint32_t daysInYear = (runtime::RuntimeTime::isLeapYear(year)) ? 366 : 365;

        // If the time fits within the current year's day count
        if (timep < static_cast<time_t>(daysInYear))
        {
            result.tm_year = year;
            const std::uint16_t isLeapYear = (runtime::RuntimeTime::isLeapYear(year)) ? 1 : 0;

            // Find the month using binary search for better performance
            int low = 0, high = 12;
            while (low < high)
            {
                int mid = (low + high) >> 1;
                if (g_mon_yday[isLeapYear][mid] <= timep)
                {
                    low = mid + 1;
                }
                else
                {
                    high = mid;
                }
            }

            // The month is the previous index
            const int monthIndex = low - 1;

            // Keep tm_mon in standard format (0-11) throughout
            if (RUNTIME_CORE_UNLIKELY(monthIndex < 0))
            {
                return -1; // Error: invalid month index
            }

            result.tm_mon = monthIndex; // 0-11 format (tm standard)
            result.tm_mday = static_cast<std::int32_t>(timep - g_mon_yday[isLeapYear][monthIndex]) + 1;
            result.tm_yday = static_cast<std::int32_t>(timep); // 0-based day of year
            break;
        }

        // Subtract the days for the current year and move to the next year
        timep -= daysInYear;
        ++year;
        ++iterations;
    }

    // Check if we exceeded the maximum iterations
    if (RUNTIME_CORE_UNLIKELY(iterations >= MAX_YEAR_ITERATIONS))
    {
        return -1; // Error: could not determine date within reasonable iterations
    }

    // Calculate the weekday (Sunday = 0, Monday = 1, etc.)
    // Note: calculate_weekday expects 1-12 month format internally
    calculate_weekday(result);

    // Adjust the tm structure to match the expected format
    result.tm_year -= 1900; // tm_year starts from 1900
    // tm_mon is already in 0-11 format.
    result.tm_isdst = 0; // Set DST flag to 0

    return 0;
}

// Calculate the weekday (Sunday = 0, Monday = 1, etc.)
// Implements Zeller's Congruence algorithm for Gregorian calendar
// Note: Input date must be valid, function does not validate
// Result: 0=Sunday, 1=Monday, ..., 6=Saturday
// Clarified month format handling
void runtime::RuntimeTime::calculate_weekday(tm& result) noexcept
{
    // Convert tm_mon (0-11) to Zeller format (1-12)
    std::int32_t month = result.tm_mon + 1; // Now 1-12
    std::int32_t year = result.tm_year;     // Full year (not yet adjusted to tm format)

    // January and February are treated as months 13 and 14 of the previous year
    if (month < 3)
    {
        month += 12;
        --year;
    }

    // Calculate century and year within century
    const std::int32_t century = year / 100;       // Century
    const std::int32_t yearInCentury = year % 100; // Year within century

    // Apply Zeller's formula: w = (y + y/4 + c/4 - 2c + 26(m+1)/10 + d) mod 7
    // Using bit shift optimization: y/4 = y>>2, 2c = c<<1
    constexpr std::int32_t DAYS_PER_WEEK = 7;
    result.tm_wday = (yearInCentury + (yearInCentury >> 2) + (century >> 2) - (century << 1) +
                      26 * (month + 1) / 10 + result.tm_mday) %
        DAYS_PER_WEEK;

    // Ensure weekday is non-negative
    if (result.tm_wday < 0)
    {
        result.tm_wday += DAYS_PER_WEEK;
    }
}

time_t runtime::RuntimeTime::MkTime(const tm& atm) noexcept
{
    const std::int32_t year = atm.tm_year + 1900;

    // Reject years before RUNTIME_CORE_INIT_YEAR
    if (RUNTIME_CORE_UNLIKELY(year < RUNTIME_CORE_INIT_YEAR))
    {
        return -1; // Error: year out of supported range
    }

    const bool leap = isLeapYear(static_cast<std::uint16_t>(year));
    const std::uint16_t nmDaysIndex = leap ? 1 : 0;
    std::int32_t nyDay = g_mon_yday[nmDaysIndex][atm.tm_mon];

    // Accumulate days from RUNTIME_CORE_INIT_YEAR to year - 1 (forward direction)
    for (std::int32_t currentYear = RUNTIME_CORE_INIT_YEAR; currentYear < year; ++currentYear)
    {
        nyDay += isLeapYear(static_cast<std::uint16_t>(currentYear)) ? 366 : 365;
    }

    nyDay += atm.tm_mday - 1;

    // Add base offset to align with system epoch
    return static_cast<time_t>(nyDay) * 86400 +
        static_cast<time_t>(atm.tm_hour) * 3600 +
        static_cast<time_t>(atm.tm_min) * 60 +
        static_cast<time_t>(atm.tm_sec) +
        m_zero_local_time; // Add base offset from RUNTIME_CORE_INIT_YEAR
}

std::int32_t runtime::RuntimeTime::DaysOfYear(const std::uint16_t year, const std::uint8_t month, const std::uint8_t day) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(month < 1 || month > 12 || day < 1 || day > 31))
    {
        return -1;
    }

    // Use correct leap year index for boundary check
    const bool leap = isLeapYear(year);
    const std::uint16_t leapIndex = leap ? 1 : 0;

    // Check if day exceeds maximum days in the specified month (leap-aware)
    const std::int32_t maxDaysInMonth = g_mon_yday[leapIndex][month] - g_mon_yday[leapIndex][month - 1];
    if (RUNTIME_CORE_UNLIKELY(day > maxDaysInMonth))
    {
        return -1;
    }

    return g_mon_yday[leapIndex][month - 1] + day;
}
