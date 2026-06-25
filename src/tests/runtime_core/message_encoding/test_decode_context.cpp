// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <array>

#include <gtest/gtest.h>

#include "runtime_core/message_encoding/decode_context.h"

TEST(DecodeContextTest, NullBufferForcesSafeEmptyState)
{
    const runtime::DecodeContext cxt(nullptr, 0U);

    EXPECT_EQ(cxt.getCurBuf(), nullptr);
    EXPECT_EQ(cxt.End(), nullptr);
    EXPECT_EQ(cxt.getCurOffset(), 0U);
    EXPECT_EQ(cxt.getCurBufLen(), 0U);
}

TEST(DecodeContextTest, OffsetAndRemainingLengthTrackBufferTraversal)
{
    const std::array<char, 6> buffer = {'a', 'b', 'c', 'd', 'e', 'f'};
    runtime::DecodeContext cxt(buffer.data(), buffer.size());

    EXPECT_EQ(cxt.getCurBuf(), buffer.data());
    EXPECT_EQ(cxt.End(), buffer.data() + buffer.size());
    EXPECT_EQ(cxt.getCurOffset(), 0U);
    EXPECT_EQ(cxt.getCurBufLen(), buffer.size());

    cxt.AddOffset(2U);
    EXPECT_EQ(cxt.getCurBuf(), buffer.data() + 2U);
    EXPECT_EQ(cxt.getCurOffset(), 2U);
    EXPECT_EQ(cxt.getCurBufLen(), 4U);

    cxt.AddOffset(4U);
    EXPECT_EQ(cxt.getCurBuf(), buffer.data() + buffer.size());
    EXPECT_EQ(cxt.getCurOffset(), buffer.size());
    EXPECT_EQ(cxt.getCurBufLen(), 0U);
}

TEST(DecodeContextTest, OnePastEndIsHandledAsEmptyWithoutFailure)
{
    const std::array<char, 1> buffer = {'x'};
    runtime::DecodeContext cxt(buffer.data(), buffer.size());

    cxt.AddOffset(1U);
    EXPECT_EQ(cxt.getCurBufLen(), 0U);
    EXPECT_EQ(cxt.getCurOffset(), 1U);
    EXPECT_EQ(cxt.End(), buffer.data() + 1U);
}
