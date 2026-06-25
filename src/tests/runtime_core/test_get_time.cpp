// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <ctime>
#include <type_traits>

#include <gtest/gtest.h>

#include "runtime_core/get_time.h"

namespace
{
    tm LocalTimeUsingSystem(time_t t)
    {
        tm result = {};
        localtime_r(&t, &result);
        return result;
    }

    tm GmTimeUsingSystem(time_t t)
    {
        tm result = {};
        gmtime_r(&t, &result);
        return result;
    }
}

TEST(RuntimeTimeTest, IsLeapYearAndDaysOfYearFollowCalendarRules)
{
    static_assert(noexcept(runtime::RuntimeTime::isLeapYear(2024U)));
    static_assert(noexcept(runtime::RuntimeTime::DaysOfYear(2024U, 1U, 1U)));

    EXPECT_TRUE(runtime::RuntimeTime::isLeapYear(2020));
    EXPECT_FALSE(runtime::RuntimeTime::isLeapYear(2021));
    EXPECT_TRUE(runtime::RuntimeTime::isLeapYear(2000));
    EXPECT_FALSE(runtime::RuntimeTime::isLeapYear(1900));

    EXPECT_EQ(runtime::RuntimeTime::DaysOfYear(2024, 1, 1), 1);
    EXPECT_EQ(runtime::RuntimeTime::DaysOfYear(2024, 2, 29), 60);
    EXPECT_EQ(runtime::RuntimeTime::DaysOfYear(2024, 3, 1), 61);
    EXPECT_EQ(runtime::RuntimeTime::DaysOfYear(2025, 3, 1), 60);
    EXPECT_EQ(runtime::RuntimeTime::DaysOfYear(2100, 2, 29), -1);
    EXPECT_EQ(runtime::RuntimeTime::DaysOfYear(2400, 2, 29), 60);
    EXPECT_EQ(runtime::RuntimeTime::DaysOfYear(2021, 2, 29), -1);
    EXPECT_EQ(runtime::RuntimeTime::DaysOfYear(2020, 2, 30), -1);
    EXPECT_EQ(runtime::RuntimeTime::DaysOfYear(2021, 13, 1), -1);
}

TEST(RuntimeTimeTest, GmAndLocalEpochRoundTripThroughOffsetConverters)
{
    const time_t gmZeroTime = runtime::RuntimeTime::getGmZeroTime();
    const time_t localZeroTime = runtime::RuntimeTime::InitZeroTime(true);

    EXPECT_EQ(runtime::RuntimeTime::localtime2gmtime(runtime::RuntimeTime::gmtime2localtime(gmZeroTime)), gmZeroTime);
    EXPECT_EQ(runtime::RuntimeTime::gmtime2localtime(runtime::RuntimeTime::localtime2gmtime(localZeroTime)), localZeroTime);

    const time_t sampleLocal = localZeroTime + 3661;
    const time_t sampleGm = gmZeroTime + 7322;
    EXPECT_EQ(runtime::RuntimeTime::gmtime2localtime(runtime::RuntimeTime::localtime2gmtime(sampleLocal)), sampleLocal);
    EXPECT_EQ(runtime::RuntimeTime::localtime2gmtime(runtime::RuntimeTime::gmtime2localtime(sampleGm)), sampleGm);
}

TEST(RuntimeTimeTest, LocalTimeMatchesBoundaryDatesAroundSupportedEpoch)
{
    tm result = {};
    ASSERT_EQ(runtime::RuntimeTime::LocalTime_r(result, runtime::RuntimeTime::InitZeroTime(true)), 0);
    EXPECT_EQ(result.tm_year, 124);
    EXPECT_EQ(result.tm_mon, 0);
    EXPECT_EQ(result.tm_mday, 1);
    EXPECT_EQ(result.tm_hour, 0);
    EXPECT_EQ(result.tm_min, 0);
    EXPECT_EQ(result.tm_sec, 0);
    EXPECT_EQ(result.tm_yday, 0);

    ASSERT_EQ(runtime::RuntimeTime::LocalTime_r(result, runtime::RuntimeTime::InitZeroTime(true) + 1), 0);
    EXPECT_EQ(result.tm_year, 124);
    EXPECT_EQ(result.tm_mon, 0);
    EXPECT_EQ(result.tm_mday, 1);
    EXPECT_EQ(result.tm_sec, 1);

    ASSERT_EQ(runtime::RuntimeTime::LocalTime_r(result, runtime::RuntimeTime::InitZeroTime(true) + 86400), 0);
    EXPECT_EQ(result.tm_year, 124);
    EXPECT_EQ(result.tm_mon, 0);
    EXPECT_EQ(result.tm_mday, 2);
    EXPECT_EQ(result.tm_yday, 1);

    const time_t nextYearStart = runtime::RuntimeTime::InitZeroTime(true) + static_cast<time_t>(366) * 86400;
    ASSERT_EQ(runtime::RuntimeTime::LocalTime_r(result, nextYearStart), 0);
    EXPECT_EQ(result.tm_year, 125);
    EXPECT_EQ(result.tm_mon, 0);
    EXPECT_EQ(result.tm_mday, 1);
    EXPECT_EQ(result.tm_yday, 0);
}

TEST(RuntimeTimeTest, LocalTimeBeforeSupportedEpochFallsBackToSystemConversion)
{
    const time_t fallbackTime = runtime::RuntimeTime::InitZeroTime(true) - 1;
    tm result = {};
    const tm expected = LocalTimeUsingSystem(fallbackTime);

    ASSERT_EQ(runtime::RuntimeTime::LocalTime_r(result, fallbackTime), 0);
    EXPECT_EQ(result.tm_year, expected.tm_year);
    EXPECT_EQ(result.tm_mon, expected.tm_mon);
    EXPECT_EQ(result.tm_mday, expected.tm_mday);
    EXPECT_EQ(result.tm_hour, expected.tm_hour);
    EXPECT_EQ(result.tm_min, expected.tm_min);
    EXPECT_EQ(result.tm_sec, expected.tm_sec);
    EXPECT_EQ(result.tm_isdst, expected.tm_isdst);
}

TEST(RuntimeTimeTest, GmTimeMatchesSystemGmtimeForCurrentTimestamps)
{
    const time_t currentTime = time(nullptr);
    tm result = {};
    runtime::RuntimeTime::GmTime_r(result, currentTime);
    const tm expected = GmTimeUsingSystem(currentTime);

    EXPECT_EQ(result.tm_year, expected.tm_year);
    EXPECT_EQ(result.tm_mon, expected.tm_mon);
    EXPECT_EQ(result.tm_mday, expected.tm_mday);
    EXPECT_EQ(result.tm_hour, expected.tm_hour);
    EXPECT_EQ(result.tm_min, expected.tm_min);
    EXPECT_EQ(result.tm_sec, expected.tm_sec);
    EXPECT_EQ(result.tm_isdst, expected.tm_isdst);
}

TEST(RuntimeTimeTest, MkTimeMatchesOffsetsWithinSupportedEpoch)
{
    tm atm = {};
    atm.tm_year = 124;
    atm.tm_mon = 0;
    atm.tm_mday = 1;
    EXPECT_EQ(runtime::RuntimeTime::MkTime(atm), runtime::RuntimeTime::InitZeroTime(true));

    atm = {};
    atm.tm_year = 124;
    atm.tm_mon = 2;
    atm.tm_mday = 1;
    atm.tm_hour = 1;
    atm.tm_min = 2;
    atm.tm_sec = 3;

    const std::int32_t dayOfYear = runtime::RuntimeTime::DaysOfYear(2024, 3, 1);
    ASSERT_EQ(dayOfYear, 61);
    const time_t expectedTime = runtime::RuntimeTime::InitZeroTime(true) +
        static_cast<time_t>(dayOfYear - 1) * 86400 +
        static_cast<time_t>(atm.tm_hour) * 3600 +
        static_cast<time_t>(atm.tm_min) * 60 +
        static_cast<time_t>(atm.tm_sec);
    EXPECT_EQ(runtime::RuntimeTime::MkTime(atm), expectedTime);
}

TEST(RuntimeTimeTest, MkTimeRejectsUnsupportedYearsAndRoundTripsLeapDay)
{
    tm atm = {};
    atm.tm_year = 123;
    atm.tm_mon = 11;
    atm.tm_mday = 31;
    EXPECT_EQ(runtime::RuntimeTime::MkTime(atm), -1);

    atm = {};
    atm.tm_year = 124;
    atm.tm_mon = 1;
    atm.tm_mday = 29;
    atm.tm_hour = 12;
    atm.tm_min = 34;
    atm.tm_sec = 56;

    const time_t generatedTime = runtime::RuntimeTime::MkTime(atm);
    ASSERT_NE(generatedTime, -1);

    tm roundTrip = {};
    ASSERT_EQ(runtime::RuntimeTime::LocalTime_r(roundTrip, generatedTime), 0);
    EXPECT_EQ(roundTrip.tm_year, atm.tm_year);
    EXPECT_EQ(roundTrip.tm_mon, atm.tm_mon);
    EXPECT_EQ(roundTrip.tm_mday, atm.tm_mday);
    EXPECT_EQ(roundTrip.tm_hour, atm.tm_hour);
    EXPECT_EQ(roundTrip.tm_min, atm.tm_min);
    EXPECT_EQ(roundTrip.tm_sec, atm.tm_sec);
}
