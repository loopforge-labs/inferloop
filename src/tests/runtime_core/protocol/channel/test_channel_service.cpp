// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>

#include <gtest/gtest.h>

#define private public
#include "runtime_core/protocol/channel/channel_service.h"
#undef private

namespace
{
    class TestChannelService final : public runtime::ChannelService
    {
    public:
        ChannelHandler* AllocateChannelServiceHandler() noexcept override
        {
            return nullptr;
        }
    };

    struct CloseAwareHandler
    {
        explicit CloseAwareHandler(const bool shouldCloseSelf) noexcept
            : closeResult(shouldCloseSelf)
        {
        }

        ~CloseAwareHandler() noexcept
        {
            ++destructorCalls;
        }

        bool Close() noexcept
        {
            ++closeCalls;
            return closeResult;
        }

        bool closeResult{false};
        int closeCalls{0};
        static inline int destructorCalls = 0;
    };
}

TEST(ChannelServiceTest, AllocHandleIdSkipsZeroAndMonotonicallyIncrements)
{
    TestChannelService service;

    EXPECT_EQ(service.AllocHandleID(), 1U);
    EXPECT_EQ(service.AllocHandleID(), 2U);

    service.m_handleID = UINT32_MAX;
    EXPECT_EQ(service.AllocHandleID(), 1U);
    EXPECT_EQ(service.AllocHandleID(), 2U);
}

TEST(ChannelServiceTest, ReleaseHandlerDeletesOnlyWhenCloseRequestsExternalDeletion)
{
    CloseAwareHandler::destructorCalls = 0;

    auto* deleteByService = RUNTIME_CORE_NEW(CloseAwareHandler, false);
    ASSERT_NE(deleteByService, nullptr);
    runtime::ChannelService::ReleaseHandler(deleteByService);
    EXPECT_EQ(CloseAwareHandler::destructorCalls, 1);

    auto* selfOwned = RUNTIME_CORE_NEW(CloseAwareHandler, true);
    ASSERT_NE(selfOwned, nullptr);
    runtime::ChannelService::ReleaseHandler(selfOwned);
    EXPECT_EQ(selfOwned->closeCalls, 1);
    EXPECT_EQ(CloseAwareHandler::destructorCalls, 1);
    RUNTIME_CORE_DELETE(selfOwned);
    EXPECT_EQ(CloseAwareHandler::destructorCalls, 2);
}
