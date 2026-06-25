// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <string>

#include <gtest/gtest.h>

#include "runtime_core/reactor/reactor_utils.h"

TEST(ReactorUtilsTest, ValidatesStandardMasksAndRejectsErrorOnlyMask)
{
    EXPECT_TRUE(runtime::ReactorUtils::isValidEventMask(runtime::socket::kReadMask));
    EXPECT_TRUE(runtime::ReactorUtils::isValidEventMask(runtime::socket::kWriteMask));
    EXPECT_TRUE(runtime::ReactorUtils::isValidEventMask(runtime::socket::kAcceptMask));
    EXPECT_TRUE(runtime::ReactorUtils::isValidEventMask(runtime::socket::kConnectMask));

    EXPECT_FALSE(runtime::ReactorUtils::isValidEventMask(runtime::socket::kNullMask));
    EXPECT_FALSE(runtime::ReactorUtils::isValidEventMask(runtime::socket::kErrorMask));

    EXPECT_EQ(runtime::ReactorUtils::ValidateEventMask(runtime::socket::kReadMask), 0);
    EXPECT_EQ(runtime::ReactorUtils::ValidateEventMask(runtime::socket::kWriteMask | runtime::socket::kErrorMask), 0);
    EXPECT_EQ(runtime::ReactorUtils::ValidateEventMask(runtime::socket::kErrorMask), -1);
    EXPECT_EQ(runtime::ReactorUtils::ValidateEventMask(runtime::socket::kNullMask, 7, reinterpret_cast<void*>(0x1234)), -1);
}
