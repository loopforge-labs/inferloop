// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>

#include <gtest/gtest.h>

#include "runtime_core/main.h"

namespace
{
    class MinimalMainApp final : public runtime::AppManager
    {
    public:
        static constexpr std::uint16_t kNodeType = 321U;
    };
}

TEST(MainTest, RejectsInvalidArgumentVectorBeforeAppStartup)
{
    EXPECT_EQ((runtime::runtimeMain<MinimalMainApp>(0, nullptr)), -1);

    char* argv[] = {nullptr};
    EXPECT_EQ((runtime::runtimeMain<MinimalMainApp>(1, argv)), -1);
}

TEST(MainTest, SimpleAppManagerExposesConfiguredNodeTypeAtCompileTime)
{
    using App = runtime::SimpleAppManager<77U>;
    EXPECT_EQ(App::kNodeType, 77U);
}
