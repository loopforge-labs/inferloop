// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstring>

#include <gtest/gtest.h>

#include "runtime_core/protocol/gateway/gateway_service_msg.h"

TEST(GatewayServiceMsgTest, HeaderEncodeDecodeRoundTripsLengthAndType)
{
    runtime::GatewayProtServiceMsg header(123U, 45U);
    char buffer[runtime::GatewayProtServiceMsg::K_MESSAGE_HEAD_SIZE] = {};

    header.encode(buffer);

    runtime::GatewayProtServiceMsg decoded;
    decoded.decode(buffer);

    EXPECT_EQ(decoded.getMsgLength(), 123U);
    EXPECT_EQ(decoded.getMsgType(), 45U);
}

TEST(GatewayServiceMsgTest, ParseHeaderReportsMissingBytesAndCompletePayload)
{
    runtime::GatewayProtServiceMsg header(6U, 9U);
    char buffer[runtime::GatewayProtServiceMsg::K_MESSAGE_HEAD_SIZE + 6U] = {};
    header.encode(buffer);

    runtime::GatewayProtServiceMsg parsed;
    runtime::SMessageParseResult result{runtime::PARSE_STATUS::kFailure, 0U, nullptr};

    EXPECT_FALSE(runtime::GatewayParseHeaderAndCheckSize(buffer, 2U, parsed, result));
    EXPECT_EQ(result.m_status, runtime::PARSE_STATUS::kNotEnoughData);
    EXPECT_EQ(result.m_byteCount, static_cast<std::uint32_t>(runtime::GatewayProtServiceMsg::K_MESSAGE_HEAD_SIZE - 2U));

    EXPECT_FALSE(runtime::GatewayParseHeaderAndCheckSize(buffer, runtime::GatewayProtServiceMsg::K_MESSAGE_HEAD_SIZE + 3U, parsed, result));
    EXPECT_EQ(result.m_status, runtime::PARSE_STATUS::kNotEnoughData);
    EXPECT_EQ(result.m_byteCount, 3U);

    EXPECT_TRUE(runtime::GatewayParseHeaderAndCheckSize(buffer, sizeof(buffer), parsed, result));
    EXPECT_EQ(parsed.getMsgLength(), 6U);
    EXPECT_EQ(parsed.getMsgType(), 9U);
    EXPECT_EQ(result.m_byteCount, static_cast<std::uint32_t>(sizeof(buffer)));
}
