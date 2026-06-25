// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <set>

#include <gtest/gtest.h>

#include "runtime_core/transmit/ip_address.h"

TEST(IpAddressTest, ConstructorsAndMutatorsExposeAddressAndPort) {
    runtime::IpAddress empty;
    EXPECT_TRUE(empty.getIpAddr().empty());
    EXPECT_EQ(empty.getPort(), 0U);

    runtime::IpAddress fromChars("127.0.0.1", 8080U);
    EXPECT_EQ(fromChars.getIpAddr(), "127.0.0.1");
    EXPECT_EQ(fromChars.getPort(), 8080U);

    runtime::RuntimeString text("10.0.0.5");
    runtime::IpAddress fromString(text);
    EXPECT_EQ(fromString.getIpAddr(), "10.0.0.5");
    EXPECT_EQ(fromString.getPort(), 0U);

    fromString.setIpAddr("192.168.1.10");
    fromString.setPort(9000U);
    EXPECT_EQ(fromString.getIpAddr(), "192.168.1.10");
    EXPECT_EQ(fromString.getPort(), 9000U);

    fromString.Clear();
    EXPECT_TRUE(fromString.getIpAddr().empty());
    EXPECT_EQ(fromString.getPort(), 0U);
}

TEST(IpAddressTest, EqualityAndOrderingUseAddressThenPort) {
    runtime::IpAddress first("127.0.0.1", 80U);
    runtime::IpAddress same("127.0.0.1", 80U);
    runtime::IpAddress differentPort("127.0.0.1", 81U);
    runtime::IpAddress differentIp("127.0.0.2", 1U);

    EXPECT_EQ(first, same);
    EXPECT_NE(first, differentPort);
    EXPECT_LT(first, differentPort);
    EXPECT_LT(first, differentIp);

    std::set<runtime::IpAddress> values{differentIp, differentPort, first, same};
    ASSERT_EQ(values.size(), 3U);

    auto it = values.begin();
    EXPECT_EQ(it->getIpAddr(), "127.0.0.1");
    EXPECT_EQ(it->getPort(), 80U);
    ++it;
    EXPECT_EQ(it->getPort(), 81U);
    ++it;
    EXPECT_EQ(it->getIpAddr(), "127.0.0.2");
}
