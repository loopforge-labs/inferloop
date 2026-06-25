// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <string_view>
#include <type_traits>

#include <gtest/gtest.h>

#include "runtime_core/comm_def.h"
#include "runtime_core/msg_type_utils.h"

namespace
{
    using runtime::MSG_TYPE;
}

TEST(MsgTypeUtilsTest, ReturnsKnownSystemMessageNames)
{
    EXPECT_EQ(runtime::getMsgTypeName(static_cast<std::uint16_t>(MSG_TYPE::kNull)), "kNull");
    EXPECT_EQ(runtime::getMsgTypeName(static_cast<std::uint16_t>(MSG_TYPE::kServiceStop)), "kServiceStop");
    EXPECT_EQ(runtime::getMsgTypeName(static_cast<std::uint16_t>(MSG_TYPE::kServiceExit)), "kServiceExit");
    EXPECT_EQ(runtime::getMsgTypeName(static_cast<std::uint16_t>(MSG_TYPE::kAcceptControlRequest)), "kAcceptControlRequest");
    EXPECT_EQ(runtime::getMsgTypeName(static_cast<std::uint16_t>(MSG_TYPE::kDispatcherInfoChange)), "kDispatcherInfoChange");
    EXPECT_EQ(runtime::getMsgTypeName(static_cast<std::uint16_t>(MSG_TYPE::kGarbageReclaim)), "kGarbageReclaim");
    EXPECT_EQ(runtime::getMsgTypeName(static_cast<std::uint16_t>(MSG_TYPE::kWriteLog)), "kWriteLog");
}

TEST(MsgTypeUtilsTest, DistinguishesUnknownAndUserDefinedMessages)
{
    const auto minUser = static_cast<std::uint16_t>(MSG_TYPE::kUserMsgBase);
    ASSERT_GT(minUser, 0U);

    EXPECT_EQ(runtime::getMsgTypeName(minUser), "kUserMsgBase");
    EXPECT_EQ(runtime::getMsgTypeName(static_cast<std::uint16_t>(minUser + 1U)), "USER_DEFINED_MSG");
    EXPECT_EQ(runtime::getMsgTypeName(static_cast<std::uint16_t>(0xFFFFU)), "USER_DEFINED_MSG");
    EXPECT_EQ(runtime::getMsgTypeName(0x0003U), "UNKNOWN_MSG_TYPE");
    EXPECT_EQ(runtime::getMsgTypeName(0x0004U), "UNKNOWN_MSG_TYPE");
}

TEST(MsgTypeUtilsTest, ApiReturnsStableStringViewsAndIsNoexcept)
{
    static_assert(std::is_same_v<decltype(runtime::getMsgTypeName(0U)), std::string_view>);
    static_assert(noexcept(runtime::getMsgTypeName(0U)));

    const std::string_view nullName = runtime::getMsgTypeName(static_cast<std::uint16_t>(MSG_TYPE::kNull));
    const std::string_view nullNameAgain = runtime::getMsgTypeName(static_cast<std::uint16_t>(MSG_TYPE::kNull));
    const std::string_view userName = runtime::getMsgTypeName(
        static_cast<std::uint16_t>(static_cast<std::uint16_t>(MSG_TYPE::kUserMsgBase) + 1U));

    EXPECT_EQ(nullName, "kNull");
    EXPECT_EQ(nullName.data(), nullNameAgain.data());
    EXPECT_EQ(userName, "USER_DEFINED_MSG");
    EXPECT_FALSE(userName.empty());
}
