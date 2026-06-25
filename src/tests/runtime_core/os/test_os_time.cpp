// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <chrono>
#include <ctime>

#include <gtest/gtest.h>

#include "runtime_core/os/os_time.h"

TEST(OsTimeTest, SteadyClockAndCurrentTimeAreMonotonicEnoughForBasicUse)
{
    const auto steadyBefore = runtime::socket::SteadyClockUs();
    const auto currentBefore = runtime::socket::getCurrentTimeInMicroseconds();

    runtime::socket::Msleep(5U);

    const auto steadyAfter = runtime::socket::SteadyClockUs();
    const auto currentAfter = runtime::socket::getCurrentTimeInMicroseconds();

    EXPECT_GE(steadyAfter, steadyBefore);
    EXPECT_GE(currentAfter, currentBefore);
    EXPECT_GE(steadyAfter - steadyBefore, 1000U);
}

TEST(OsTimeTest, BootTimeAndTimezoneQueriesReturnPlausibleValues)
{
    const auto bootMillis = runtime::socket::getBootTimeInMillis();
    const auto bootMicros = runtime::socket::getBootTimeInMicroseconds();
    const auto currentMicros = runtime::socket::getCurrentTimeInMicroseconds();
    const auto timezoneOffset = runtime::socket::getTimezoneOffset();

    EXPECT_GT(bootMillis, 0U);
    EXPECT_GT(bootMicros, 0U);
    EXPECT_LT(bootMicros, currentMicros);
    EXPECT_GE(timezoneOffset, -24 * 3600);
    EXPECT_LE(timezoneOffset, 24 * 3600);
}

TEST(OsTimeTest, GmTimeLocalTimeAndTimegmRoundTripFixedTimestamp)
{
    const std::time_t epoch = 1700000000;

    std::tm utc{};
    runtime::socket::GmTime_r(utc, epoch);
    EXPECT_EQ(utc.tm_year + 1900, 2023);

    std::tm local{};
    runtime::socket::LocalTime_r(local, epoch);
    EXPECT_GE(local.tm_mon, 0);
    EXPECT_LE(local.tm_mon, 11);

    std::tm utcCopy = utc;
    EXPECT_EQ(runtime::socket::timegm(&utcCopy), epoch);
    EXPECT_EQ(runtime::socket::timegm(nullptr), static_cast<std::time_t>(-1));
}
