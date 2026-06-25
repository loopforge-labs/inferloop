// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cerrno>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

#include <gtest/gtest.h>

#include "runtime_core/reactor/reactor_handler.h"

namespace
{
    void CloseFdIfValid(const int fd) noexcept
    {
        if (fd != RUNTIME_CORE_INVALID_HANDLE)
        {
            (void)::close(fd);
        }
    }

    void CreateSocketPair(int (&fds)[2])
    {
        ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM, 0, fds), 0);
    }
}

TEST(ReactorHandlerTest, DefaultStateAndServiceMaskUpdatesAreStable)
{
    runtime::ReactorHandler handler;

    EXPECT_EQ(handler.getHandle(), RUNTIME_CORE_INVALID_HANDLE);
    EXPECT_FALSE(handler.hasValidHandle());
    EXPECT_EQ(handler.getServiceMask(), runtime::socket::kNullMask);
    EXPECT_EQ(handler.getCloseMode(), runtime::socket::CloseMode::Immediate);

    EXPECT_EQ(handler.setServiceMask(runtime::socket::kReadMask), runtime::socket::kReadMask);
    EXPECT_EQ(handler.setServiceMask(runtime::socket::kWriteMask),
              runtime::socket::kReadMask | runtime::socket::kWriteMask);
    EXPECT_EQ(handler.clearServiceMask(runtime::socket::kReadMask), runtime::socket::kWriteMask);

    handler.resetServiceMask();
    EXPECT_EQ(handler.getServiceMask(), runtime::socket::kNullMask);
}

TEST(ReactorHandlerTest, AdoptReleaseAndSocketViewFollowHandleOwnership)
{
    int fds[2] = {RUNTIME_CORE_INVALID_HANDLE, RUNTIME_CORE_INVALID_HANDLE};
    CreateSocketPair(fds);

    runtime::ReactorHandler handler;
    handler.adoptSocket(fds[0], runtime::socket::CloseMode::Graceful);

    EXPECT_TRUE(handler.hasValidHandle());
    EXPECT_EQ(handler.getHandle(), fds[0]);
    EXPECT_EQ(handler.nativeHandle(), fds[0]);
    EXPECT_EQ(handler.getSocketView().getHandle(), fds[0]);
    EXPECT_EQ(handler.getCloseMode(), runtime::socket::CloseMode::Graceful);

    const int released = handler.releaseSocket();
    EXPECT_EQ(released, fds[0]);
    EXPECT_EQ(handler.getHandle(), RUNTIME_CORE_INVALID_HANDLE);
    EXPECT_FALSE(handler.hasValidHandle());

    CloseFdIfValid(released);
    CloseFdIfValid(fds[1]);
}

TEST(ReactorHandlerTest, ResetSocketClosesPreviousHandleAndAdoptsNewOne)
{
    int oldPair[2] = {RUNTIME_CORE_INVALID_HANDLE, RUNTIME_CORE_INVALID_HANDLE};
    int newPair[2] = {RUNTIME_CORE_INVALID_HANDLE, RUNTIME_CORE_INVALID_HANDLE};
    CreateSocketPair(oldPair);
    CreateSocketPair(newPair);

    runtime::ReactorHandler handler;
    handler.adoptSocket(oldPair[0], runtime::socket::CloseMode::Immediate);
    handler.resetSocket(newPair[0], runtime::socket::CloseMode::Immediate);

    errno = 0;
    EXPECT_EQ(::fcntl(oldPair[0], F_GETFD), -1);
    EXPECT_EQ(errno, EBADF);
    EXPECT_EQ(handler.getHandle(), newPair[0]);
    EXPECT_EQ(handler.getCloseMode(), runtime::socket::CloseMode::Immediate);

    handler.closeHandle();
    CloseFdIfValid(oldPair[1]);
    CloseFdIfValid(newPair[1]);
}

TEST(ReactorHandlerTest, CloseHandleInvalidatesDescriptorAndTracksMode)
{
    int fds[2] = {RUNTIME_CORE_INVALID_HANDLE, RUNTIME_CORE_INVALID_HANDLE};
    CreateSocketPair(fds);

    runtime::ReactorHandler handler{runtime::socket::SocketView(fds[0])};
    EXPECT_TRUE(handler.hasValidHandle());

    handler.closeHandle();

    errno = 0;
    EXPECT_EQ(::fcntl(fds[0], F_GETFD), -1);
    EXPECT_EQ(errno, EBADF);
    EXPECT_EQ(handler.getHandle(), RUNTIME_CORE_INVALID_HANDLE);
    EXPECT_FALSE(handler.hasValidHandle());

    handler.closeHandle(runtime::socket::CloseMode::Graceful);
    EXPECT_EQ(handler.getCloseMode(), runtime::socket::CloseMode::Graceful);

    CloseFdIfValid(fds[1]);
}
