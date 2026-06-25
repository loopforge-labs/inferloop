// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <gtest/gtest.h>

#include "runtime_core/project_assert.h"

TEST(ProjectAssertTest, VerifyAlwaysEvaluatesExpressionSideEffects)
{
    int counter = 0;
    RUNTIME_CORE_VERIFY(++counter == 1);
    EXPECT_EQ(counter, 1);
}

TEST(ProjectAssertTest, AssertAndAssertMsgRespectBuildModeWhileAcceptingTrueExpressions)
{
    int counter = 0;
    RUNTIME_CORE_ASSERT(++counter == 1);
#if defined(NDEBUG)
    EXPECT_EQ(counter, 0);
#else
    EXPECT_EQ(counter, 1);
#endif

    counter = 0;
    RUNTIME_CORE_ASSERT_MSG(++counter == 1, "counter should increment");
#if defined(NDEBUG)
    EXPECT_EQ(counter, 0);
#else
    EXPECT_EQ(counter, 1);
#endif
}

TEST(ProjectAssertTest, DebugOnlyExpressionMatchesCurrentBuildMode)
{
    int counter = 0;
    RUNTIME_CORE_DEBUG_ONLY(++counter);

#if defined(NDEBUG)
    EXPECT_EQ(counter, 0);
#else
    EXPECT_EQ(counter, 1);
#endif
}
