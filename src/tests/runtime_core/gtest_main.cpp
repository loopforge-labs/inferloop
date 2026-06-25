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

    // Keep the old test runner's signal-safety setup, but drop the legacy app
    // manager bootstrap that no longer matches the trimmed runtime_core tree.
    if (runtime::socket::InitSigHandler() != 0)
    {
        return -1;
    }

    return RUN_ALL_TESTS();
}
