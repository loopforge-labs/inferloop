// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>
#include <limits>
#include <string>

#include <gtest/gtest.h>

#include "runtime_core/utils/string_utils.h"

TEST(StringUtilsTest, IsSpaceUsesProjectSpecificWhitespaceSet)
{
    static_assert(runtime::isSpace(' '));
    static_assert(runtime::isSpace('\t'));
    static_assert(runtime::isSpace('\v'));
    static_assert(!runtime::isSpace('\n'));
    static_assert(!runtime::isSpace('\r'));

    EXPECT_TRUE(runtime::isSpace(' '));
    EXPECT_TRUE(runtime::isSpace('\t'));
    EXPECT_TRUE(runtime::isSpace('\v'));
    EXPECT_FALSE(runtime::isSpace('\n'));
    EXPECT_FALSE(runtime::isSpace('\r'));
    EXPECT_FALSE(runtime::isSpace('A'));
}

TEST(StringUtilsTest, StringEqualityHandlesZeroLengthNullAndAliasedBuffers)
{
    const char same[] = "abc";
    const char diff[] = "abd";

    EXPECT_TRUE(runtime::isStringEqual(nullptr, 0, nullptr, 0));
    EXPECT_TRUE(runtime::isStringEqual(nullptr, 0, same, 0));
    EXPECT_TRUE(runtime::isStringEqual(same, 3, same, 3));
    EXPECT_TRUE(runtime::isStringEqual(same, 3, "abc", 3));
    EXPECT_FALSE(runtime::isStringEqual(same, 3, diff, 3));
    EXPECT_FALSE(runtime::isStringEqual(same, 3, nullptr, 3));
    EXPECT_FALSE(runtime::isStringEqual(same, 3, same, 2));
}

TEST(StringUtilsTest, ItoaAndAtoiHandleIntegralTypesAndErrors)
{
    char buffer[64] = {};
    EXPECT_EQ(runtime::Itoa(buffer, sizeof(buffer), -12345), 6U);
    EXPECT_STREQ(buffer, "-12345");

    std::int32_t value = 0;
    runtime::Atoi(value, "-12345", 6U);
    EXPECT_EQ(value, -12345);

    runtime::Atoi(value, "12x45", 5U);
    EXPECT_EQ(value, 0);

    EXPECT_EQ(runtime::Itoa(buffer, 0U, 7), 0U);
    EXPECT_EQ(runtime::Itoa(static_cast<char*>(nullptr), sizeof(buffer), 7), 0U);
}

TEST(StringUtilsTest, ItoaAndAtoiHandleFloatingPointValues)
{
    char buffer[64] = {};
    const std::size_t written = runtime::Itoa(buffer, sizeof(buffer), 12.5);
    ASSERT_GT(written, 0U);

    double decoded = 0.0;
    runtime::Atoi(decoded, buffer, written);
    EXPECT_DOUBLE_EQ(decoded, 12.5);

    runtime::Atoi(decoded, "bad", 3U);
    EXPECT_DOUBLE_EQ(decoded, 0.0);
}

TEST(StringUtilsTest, GetNumLengthCountsZeroSignedAndUnsignedLimits)
{
    EXPECT_EQ(runtime::getNumLength(0), 1U);
    EXPECT_EQ(runtime::getNumLength(9), 1U);
    EXPECT_EQ(runtime::getNumLength(10), 2U);
    EXPECT_EQ(runtime::getNumLength(-1), 2U);
    EXPECT_EQ(runtime::getNumLength(-999), 4U);
    EXPECT_EQ(runtime::getNumLength(std::numeric_limits<std::int32_t>::min()), 11U);
    EXPECT_EQ(runtime::getNumLength(std::numeric_limits<std::uint64_t>::max()), 20U);
}

TEST(StringUtilsTest, BoolAtoiRecognizesCanonicalAndFallbackForms)
{
    bool value = false;

    runtime::Atoi(value, "true", 4U);
    EXPECT_TRUE(value);
    runtime::Atoi(value, "YES", 3U);
    EXPECT_TRUE(value);
    runtime::Atoi(value, "off", 3U);
    EXPECT_FALSE(value);
    runtime::Atoi(value, "0", 1U);
    EXPECT_FALSE(value);
    runtime::Atoi(value, "1", 1U);
    EXPECT_TRUE(value);
    runtime::Atoi(value, "maybe", 5U);
    EXPECT_TRUE(value);
    runtime::Atoi(value, nullptr, 0U);
    EXPECT_FALSE(value);
}
