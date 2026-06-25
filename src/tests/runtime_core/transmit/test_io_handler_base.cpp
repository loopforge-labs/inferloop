// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "runtime_core/allocator.h"
#define private public
#include "runtime_core/transmit/io_handler_base.h"
#undef private

namespace
{
    struct FakeIoReactorBase
    {
        FakeIoReactorBase() noexcept = default;
        explicit FakeIoReactorBase(const int tag) noexcept
            : ctorTag(tag)
        {
        }

        virtual ~FakeIoReactorBase() noexcept = default;

        runtime::SMessageParseResult OnParseMessage(char* buffer, std::size_t len) noexcept
        {
            lastBuffer = buffer;
            lastLength = len;

            if (scriptIndex < script.size())
            {
                return script[scriptIndex++];
            }

            return {runtime::PARSE_STATUS::kNotEnoughData, 1U, nullptr};
        }

        int ctorTag{0};
        std::vector<runtime::SMessageParseResult> script;
        std::size_t scriptIndex{0};
        char* lastBuffer{nullptr};
        std::size_t lastLength{0};
    };

    class TestIoHandler final : public runtime::IoHandlerBase<FakeIoReactorBase>
    {
    public:
        using runtime::IoHandlerBase<FakeIoReactorBase>::IoHandlerBase;

        void appendBytes(const std::string& bytes) noexcept
        {
            std::memcpy(getCurBuf(), bytes.data(), bytes.size());
        }
    };
}

TEST(IoHandlerBaseTest, InitResetAndExitManageBufferState)
{
    TestIoHandler handler(77);
    EXPECT_EQ(handler.ctorTag, 77);

    EXPECT_EQ(handler.Init(16U), 0);
    EXPECT_NE(handler.m_msgBuf, nullptr);
    EXPECT_EQ(handler.getCurBufLen(), 16U);
    EXPECT_EQ(handler.getBufferedBytes(), 0U);

    handler.m_front = 5U;
    handler.Reset();
    EXPECT_EQ(handler.getBufferedBytes(), 0U);

    EXPECT_EQ(handler.Init(16U), 0);
    EXPECT_EQ(handler.getCurBufLen(), 16U);

    EXPECT_EQ(handler.Init(32U), 0);
    EXPECT_EQ(handler.getCurBufLen(), 32U);

    handler.Exit();
    EXPECT_EQ(handler.m_msgBuf, nullptr);
    EXPECT_EQ(handler.getBufferedBytes(), 0U);
}

TEST(IoHandlerBaseTest, ProcMsgReturnsSuccessWhenParserConsumesAllBufferedBytes)
{
    TestIoHandler handler;
    ASSERT_EQ(handler.Init(16U), 0);
    handler.appendBytes("abc");
    handler.script.push_back({runtime::PARSE_STATUS::kSuccess, 3U, nullptr});

    EXPECT_EQ(handler.ProcMsg(3), runtime::PROC_MSG_RESULT::kSuccess);
    EXPECT_EQ(handler.getBufferedBytes(), 0U);
    EXPECT_EQ(handler.lastLength, 3U);
}

TEST(IoHandlerBaseTest, ProcMsgCompactsOrGrowsBufferWhenMoreDataIsNeeded)
{
    TestIoHandler compacting;
    ASSERT_EQ(compacting.Init(8U), 0);
    compacting.appendBytes("abcdef");
    compacting.script.push_back({runtime::PARSE_STATUS::kSuccess, 4U, nullptr});
    compacting.script.push_back({runtime::PARSE_STATUS::kNotEnoughData, 2U, nullptr});

    EXPECT_EQ(compacting.ProcMsg(6), runtime::PROC_MSG_RESULT::kNeedMoreData);
    EXPECT_EQ(compacting.getBufferedBytes(), 2U);
    EXPECT_EQ(std::string(compacting.m_msgBuf, compacting.m_msgBuf + 2U), "ef");
    EXPECT_EQ(compacting.getCurBufLen(), 6U);

    TestIoHandler growing;
    ASSERT_EQ(growing.Init(8U), 0);
    growing.appendBytes("abcdef");
    growing.script.push_back({runtime::PARSE_STATUS::kSuccess, 4U, nullptr});
    growing.script.push_back({runtime::PARSE_STATUS::kNotEnoughData, 7U, nullptr});

    EXPECT_EQ(growing.ProcMsg(6), runtime::PROC_MSG_RESULT::kNeedMoreData);
    EXPECT_EQ(growing.getBufferedBytes(), 2U);
    EXPECT_EQ(growing.m_msgBufSize, 9U);
    EXPECT_EQ(std::string(growing.m_msgBuf, growing.m_msgBuf + 2U), "ef");
}

TEST(IoHandlerBaseTest, ProcMsgDetectsOverflowErrorsAndSpecialParserStatuses)
{
    TestIoHandler handler;
    ASSERT_EQ(handler.Init(8U), 0);
    handler.m_front = 7U;
    EXPECT_EQ(handler.ProcMsg(2), runtime::PROC_MSG_RESULT::kError);
    handler.Reset();

    handler.script.push_back({runtime::PARSE_STATUS::kFailure, 0U, nullptr});
    EXPECT_EQ(handler.ProcMsg(0), runtime::PROC_MSG_RESULT::kError);

    handler.Reset();
    handler.script.clear();
    handler.scriptIndex = 0;
    handler.script.push_back({runtime::PARSE_STATUS::kObjectDeleted, 0U, nullptr});
    EXPECT_EQ(handler.ProcMsg(0), runtime::PROC_MSG_RESULT::kObjectDeleted);
}

TEST(IoHandlerBaseTest, InitRejectsZeroSizedBuffer)
{
    TestIoHandler handler;
    EXPECT_EQ(handler.Init(0U), -1);
}
