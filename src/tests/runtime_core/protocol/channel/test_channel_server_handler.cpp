// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>

#include <gtest/gtest.h>

#include "runtime_core/protocol/channel/channel_server_handler.h"

namespace
{
    struct DummyChannelService
    {
    };

    class FakeChannelReactorBase
    {
    public:
        explicit FakeChannelReactorBase(const int tag) noexcept
            : ctorTag(tag)
        {
        }

        virtual ~FakeChannelReactorBase() noexcept = default;

        int ctorTag{0};
    };
}

TEST(ChannelServerHandlerTest, PreservesCtorForwardingAndHandleIdentity)
{
    runtime::ChannelServerHandler<DummyChannelService, FakeChannelReactorBase> server(4321U, 99);
    EXPECT_EQ(server.getHandleID(), 4321U);
    EXPECT_EQ(server.ctorTag, 99);
}
