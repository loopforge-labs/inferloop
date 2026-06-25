// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>

#include <gtest/gtest.h>

#include "runtime_core/utils/bit_utils.h"

namespace
{
    enum class TestFlags : std::uint8_t
    {
        None = 0x00,
        Read = 0x01,
        Write = 0x02,
        Error = 0x04
    };
}

TEST(BitUtilsTest, IntegralMasksCanBeQueriedSetAndCleared)
{
    std::uint32_t word = 0U;

    EXPECT_TRUE(runtime::isBitDisabled(word, 0x1U));
    runtime::setBits(word, 0x3U);
    EXPECT_TRUE(runtime::isBitEnabled(word, 0x1U));
    EXPECT_TRUE(runtime::isBitEnabled(word, 0x2U));

    runtime::clearBits(word, 0x1U);
    EXPECT_FALSE(runtime::isBitEnabled(word, 0x1U));
    EXPECT_TRUE(runtime::isBitEnabled(word, 0x2U));
}

TEST(BitUtilsTest, EnumClassMasksAreSupportedThroughUnderlyingTypes)
{
    TestFlags flags = TestFlags::None;

    runtime::setBits(flags, TestFlags::Read);
    EXPECT_TRUE(runtime::isBitEnabled(flags, TestFlags::Read));
    EXPECT_TRUE(runtime::isBitDisabled(flags, TestFlags::Write));

    runtime::setBits(flags, TestFlags::Error);
    EXPECT_TRUE(runtime::isBitEnabled(flags, TestFlags::Error));

    runtime::clearBits(flags, TestFlags::Read);
    EXPECT_FALSE(runtime::isBitEnabled(flags, TestFlags::Read));
    EXPECT_TRUE(runtime::isBitEnabled(flags, TestFlags::Error));
}
