// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cerrno>
#include <cstdint>
#include <unistd.h>

#include <gtest/gtest.h>

#include "runtime_core/reactor/event_fd_notifier.h"

TEST(EventFdNotifierTest, OpenNotifyRecvAndCloseManageEventfdState)
{
    runtime::EventFdNotifier notifier;
    EXPECT_EQ(notifier.getHandle(), RUNTIME_CORE_INVALID_HANDLE);

    ASSERT_EQ(notifier.Open(), 0);
    const auto fd = notifier.getHandle();
    ASSERT_NE(fd, RUNTIME_CORE_INVALID_HANDLE);

    EXPECT_EQ(notifier.Open(), 0);
    EXPECT_EQ(notifier.getHandle(), fd);

    notifier.Notify();
    notifier.Notify();

    std::uint64_t aggregated = 0;
    ASSERT_EQ(::read(fd, &aggregated, sizeof(aggregated)), static_cast<ssize_t>(sizeof(aggregated)));
    EXPECT_EQ(aggregated, 2U);

    notifier.Notify();
    notifier.Recv();

    aggregated = 0;
    errno = 0;
    EXPECT_EQ(::read(fd, &aggregated, sizeof(aggregated)), -1);
    EXPECT_EQ(errno, EAGAIN);

    notifier.Close();
    EXPECT_EQ(notifier.getHandle(), RUNTIME_CORE_INVALID_HANDLE);
    notifier.Close();
}

TEST(EventFdNotifierTest, NotifyAndRecvOnInvalidHandleAreSafe)
{
    runtime::EventFdNotifier notifier;
    notifier.Notify();
    notifier.Recv();
    SUCCEED();
}
