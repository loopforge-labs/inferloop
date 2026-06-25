// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <gtest/gtest.h>

#include "runtime_core/os/os_signal.h"

int main(int argc, char* argv[])
{
    if (argc < 1 || argv == nullptr)
    {
        return -1;
    }

    testing::InitGoogleTest(&argc, argv);
    GTEST_FLAG_SET(death_test_style, "threadsafe");

    if (runtime::socket::InitSigHandler() != 0)
    {
        return -1;
    }

    return RUN_ALL_TESTS();
}
