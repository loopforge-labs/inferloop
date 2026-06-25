// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>

#include <gtest/gtest.h>

#include "runtime_core/utils/byte_order.h"

TEST(ByteOrderTest, SwapHelpersMatchExpectedConstants)
{
#if defined(RUNTIME_CORE_LITTLE_ENDIAN)
    static_assert(runtime::ByteOrderSwap32(0x01020304U) == 0x04030201U);
    static_assert(runtime::ByteOrderSwap64(0x0102030405060708ULL) == 0x0807060504030201ULL);

    EXPECT_EQ(runtime::ByteOrderSwap32(0x11223344U), 0x44332211U);
    EXPECT_EQ(runtime::ByteOrderSwap64(0x0123456789ABCDEFULL), 0xEFCDAB8967452301ULL);
#else
    SUCCEED();
#endif
}

TEST(ByteOrderTest, IntegralTypesRoundTripThroughHostNetworkConversions)
{
#if defined(RUNTIME_CORE_LITTLE_ENDIAN)
    std::uint16_t u16 = 0x1234U;
    std::uint32_t u32 = 0x12345678U;
    std::uint64_t u64 = 0x0123456789ABCDEFULL;
    std::int16_t i16 = static_cast<std::int16_t>(0x1234);
    std::int32_t i32 = 0x12345678;
    std::int64_t i64 = static_cast<std::int64_t>(0x0123456789ABCDEFULL);

    const auto originalU16 = u16;
    const auto originalU32 = u32;
    const auto originalU64 = u64;
    const auto originalI16 = i16;
    const auto originalI32 = i32;
    const auto originalI64 = i64;

    runtime::Htonx(u16);
    runtime::Htonx(u32);
    runtime::Htonx(u64);
    runtime::Htonx(i16);
    runtime::Htonx(i32);
    runtime::Htonx(i64);

    EXPECT_EQ(u16, static_cast<std::uint16_t>(0x3412U));
    EXPECT_EQ(u32, 0x78563412U);
    EXPECT_EQ(u64, 0xEFCDAB8967452301ULL);

    runtime::Ntohx(u16);
    runtime::Ntohx(u32);
    runtime::Ntohx(u64);
    runtime::Ntohx(i16);
    runtime::Ntohx(i32);
    runtime::Ntohx(i64);

    EXPECT_EQ(u16, originalU16);
    EXPECT_EQ(u32, originalU32);
    EXPECT_EQ(u64, originalU64);
    EXPECT_EQ(i16, originalI16);
    EXPECT_EQ(i32, originalI32);
    EXPECT_EQ(i64, originalI64);
#else
    SUCCEED();
#endif
}

TEST(ByteOrderTest, BoolAndInt8RemainUnchanged)
{
    bool flag = true;
    std::int8_t small = -42;

    runtime::Htonx(flag);
    runtime::Ntohx(flag);
    runtime::Htonx(small);
    runtime::Ntohx(small);

    EXPECT_TRUE(flag);
    EXPECT_EQ(small, -42);
}

TEST(ByteOrderTest, FloatingPointValuesRoundTripBitExactly)
{
#if defined(RUNTIME_CORE_LITTLE_ENDIAN)
    float f = 123.25F;
    double d = -9876.5;
    const float originalF = f;
    const double originalD = d;

    runtime::Htonx(f);
    runtime::Htonx(d);

    runtime::Ntohx(f);
    runtime::Ntohx(d);

    EXPECT_EQ(std::bit_cast<std::uint32_t>(f), std::bit_cast<std::uint32_t>(originalF));
    EXPECT_EQ(std::bit_cast<std::uint64_t>(d), std::bit_cast<std::uint64_t>(originalD));
#else
    SUCCEED();
#endif
}
