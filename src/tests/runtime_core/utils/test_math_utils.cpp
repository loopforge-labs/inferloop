// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>
#include <limits>

#include <gtest/gtest.h>

#include "runtime_core/utils/math_utils.h"

TEST(MathUtilsTest, RoundUpAndRoundDownRespectPowerOfTwoBoundaries)
{
    const auto roundUp0 = runtime::RoundUp<std::uint32_t, std::uint32_t>(0U, 8U);
    const auto roundUp1 = runtime::RoundUp<std::uint32_t, std::uint32_t>(1U, 8U);
    const auto roundUp9 = runtime::RoundUp<std::uint32_t, std::uint32_t>(9U, 8U);
    const auto roundDown0 = runtime::RoundDown<std::uint32_t, std::uint32_t>(0U, 8U);
    const auto roundDown9 = runtime::RoundDown<std::uint32_t, std::uint32_t>(9U, 8U);
    const auto roundDown15 = runtime::RoundDown<std::uint32_t, std::uint32_t>(15U, 8U);

    EXPECT_EQ(roundUp0, 0U);
    EXPECT_EQ(roundUp1, 8U);
    EXPECT_EQ(roundUp9, 16U);
    EXPECT_EQ(roundDown0, 0U);
    EXPECT_EQ(roundDown9, 8U);
    EXPECT_EQ(roundDown15, 8U);
}

TEST(MathUtilsTest, MinMaxAndAbsHandleSignedUnsignedAndFloatingValues)
{
    EXPECT_EQ(runtime::Max(3, 7U), 7U);
    EXPECT_EQ(runtime::Min(3, 7U), 3U);
    EXPECT_EQ(runtime::Abs(-12), 12);
    EXPECT_EQ(runtime::Abs(12U), 12U);
    EXPECT_DOUBLE_EQ(runtime::Abs(-3.5), 3.5);
    EXPECT_EQ(runtime::Abs(std::numeric_limits<std::int32_t>::min()), std::numeric_limits<std::int32_t>::max());
}

TEST(MathUtilsTest, PowerOfTwoHelpersReturnExpectedValues)
{
    EXPECT_FALSE(runtime::isPowerOfTwo(0U));
    EXPECT_TRUE(runtime::isPowerOfTwo(1U));
    EXPECT_TRUE(runtime::isPowerOfTwo(16U));
    EXPECT_FALSE(runtime::isPowerOfTwo(18U));

    EXPECT_EQ(runtime::NextPowerOfTwo(0U), 1U);
    EXPECT_EQ(runtime::NextPowerOfTwo(1U), 1U);
    EXPECT_EQ(runtime::NextPowerOfTwo(5U), 8U);
    EXPECT_EQ(runtime::NextPowerOfTwo(16U), 16U);

    EXPECT_EQ(runtime::Log2OfPowerOfTwo(1U), 0U);
    EXPECT_EQ(runtime::Log2OfPowerOfTwo(8U), 3U);
    EXPECT_EQ(runtime::Log2OfPowerOfTwo(1024U), 10U);
}
