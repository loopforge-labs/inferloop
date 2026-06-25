// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <csignal>

#include <gtest/gtest.h>

#include "runtime_core/os/os_signal.h"

namespace
{
    void ExpectMasked(const sigset_t& mask, const int signalNumber)
    {
        EXPECT_EQ(::sigismember(&mask, signalNumber), 1);
    }

    void ExpectNotMasked(const sigset_t& mask, const int signalNumber)
    {
        EXPECT_EQ(::sigismember(&mask, signalNumber), 0);
    }
}

TEST(OsSignalTest, SignalMaskBuildersPopulateExpectedSignals)
{
    sigset_t worker{};
    sigset_t mainThread{};
    sigset_t global{};

    ASSERT_EQ(runtime::socket::BuildWorkerThreadSignalMask(&worker), 0);
    ASSERT_EQ(runtime::socket::BuildMainThreadSignalMask(&mainThread), 0);
    ASSERT_EQ(runtime::socket::BuildGlobalProcessSignalMask(&global), 0);

    ExpectMasked(worker, SIGINT);
    ExpectMasked(worker, SIGTERM);
    ExpectMasked(worker, SIGHUP);
    ExpectMasked(worker, SIGPIPE);
    ExpectMasked(worker, SIGUSR1);
    ExpectMasked(worker, SIGUSR2);
    ExpectMasked(worker, SIGALRM);
    ExpectMasked(worker, SIGIO);
    ExpectMasked(worker, SIGCHLD);

    ExpectMasked(mainThread, SIGINT);
    ExpectMasked(mainThread, SIGTERM);
    ExpectMasked(mainThread, SIGHUP);
    ExpectMasked(mainThread, SIGUSR1);
    ExpectNotMasked(mainThread, SIGPIPE);

    ExpectMasked(global, SIGPIPE);
    ExpectNotMasked(global, SIGINT);
}

TEST(OsSignalTest, SignalBuildersRejectNullMasksAndInitIsIdempotent)
{
    EXPECT_EQ(runtime::socket::BuildWorkerThreadSignalMask(nullptr), -1);
    EXPECT_EQ(runtime::socket::BuildMainThreadSignalMask(nullptr), -1);
    EXPECT_EQ(runtime::socket::BuildGlobalProcessSignalMask(nullptr), -1);

    EXPECT_EQ(runtime::socket::InitSigHandler(), 0);
    EXPECT_EQ(runtime::socket::InitSigHandler(), 0);
}
