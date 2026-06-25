// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>

#include <gtest/gtest.h>

#include "runtime_core/protocol/channel/channel_client_handler.h"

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

TEST(ChannelClientHandlerTest, PreservesCtorForwardingAndConfiguredState)
{
    runtime::IpAddress remote("10.0.0.1", 7001U);
    runtime::IpAddress local("127.0.0.1", 8002U);

    runtime::ChannelClientHandler<DummyChannelService, FakeChannelReactorBase> client(
        remote, local, runtime::PROT_TYPE::kTcp, 1234U, 77);

    EXPECT_EQ(client.getHandleID(), 1234U);
    EXPECT_EQ(client.ctorTag, 77);
    EXPECT_EQ(client.getRemoteAddr(), remote);
    EXPECT_EQ(client.getLocalAddr(), local);
    EXPECT_EQ(client.getProtType(), runtime::PROT_TYPE::kTcp);
}
