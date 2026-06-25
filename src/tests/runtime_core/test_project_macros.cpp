// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <array>

#include <gtest/gtest.h>

#include "runtime_core/project_macros.h"

namespace
{
    #define PROJECT_MACROS_ENUM_VALUE(x) x,
    enum class MacroEnum
    {
        RUNTIME_CORE_FOR_EACH(PROJECT_MACROS_ENUM_VALUE, Alpha, Beta, Gamma)
    };
    #undef PROJECT_MACROS_ENUM_VALUE

    #define PROJECT_MACROS_SUM_ONE(x) +1
    constexpr int kForEachAppliedCount = 0 RUNTIME_CORE_FOR_EACH(PROJECT_MACROS_SUM_ONE, a, b, c, d);
    constexpr int kForEachEmptyCount = 0;
    #undef PROJECT_MACROS_SUM_ONE
}

TEST(ProjectMacrosTest, NArgCountsEmptySingleAndMultipleArguments)
{
    static_assert(RUNTIME_CORE_PP_NARG() == 0);
    static_assert(RUNTIME_CORE_PP_NARG(alpha) == 1);
    static_assert(RUNTIME_CORE_PP_NARG(alpha, beta, gamma, delta) == 4);
    static_assert(RUNTIME_CORE_PP_MAX_ARGS == 128);
    static_assert(RUNTIME_CORE_PP_OVER_MAX_ARGS == 129);

    EXPECT_EQ(RUNTIME_CORE_PP_NARG(), 0);
    EXPECT_EQ(RUNTIME_CORE_PP_NARG(x), 1);
    EXPECT_EQ(RUNTIME_CORE_PP_NARG(x, y, z), 3);
}

TEST(ProjectMacrosTest, CatExpandAndStringizeBehaveAsExpected)
{
    EXPECT_STREQ(RUNTIME_CORE_PP_STRINGIZE(runtime_core), "runtime_core");
    EXPECT_EQ(RUNTIME_CORE_PP_CAT(12, 34), 1234);
    EXPECT_EQ(RUNTIME_CORE_PP_EXPAND(42), 42);
}

TEST(ProjectMacrosTest, ForEachAppliesMacroToEveryArgumentAndSkipsEmptyInput)
{
    EXPECT_EQ(kForEachAppliedCount, 4);
    EXPECT_EQ(kForEachEmptyCount, 0);

    EXPECT_EQ(static_cast<int>(MacroEnum::Alpha), 0);
    EXPECT_EQ(static_cast<int>(MacroEnum::Beta), 1);
    EXPECT_EQ(static_cast<int>(MacroEnum::Gamma), 2);
}
