// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>
#include <list>

#include <gtest/gtest.h>

#include "runtime_core/configure/yaml_configure.h"

namespace
{
    struct DummyConfig
    {
        std::int32_t YamlDecode([[maybe_unused]] const auto& node) noexcept
        {
            return 0;
        }
    };
}

TEST(YamlConfigureTest, IntegerAndStringApisRejectNullAndEmptyNamesEarly)
{
    std::int32_t value = 0;
    runtime::RuntimeString text;

    EXPECT_EQ(runtime::YamlConfigure::getProfileInteger<std::int32_t>(nullptr, value), -1);
    EXPECT_EQ(runtime::YamlConfigure::getProfileInteger<std::int32_t>("", value), -1);
    EXPECT_EQ(runtime::YamlConfigure::getProfileInteger<std::int32_t>(nullptr, "key", value), -1);
    EXPECT_EQ(runtime::YamlConfigure::getProfileInteger<std::int32_t>("section", nullptr, value), -1);
    EXPECT_EQ(runtime::YamlConfigure::getProfileInteger<std::int32_t>("", "key", value), -1);
    EXPECT_EQ(runtime::YamlConfigure::getProfileInteger<std::int32_t>("section", "", value), -1);

    EXPECT_EQ(runtime::YamlConfigure::getProfileStr(nullptr, text), -1);
    EXPECT_EQ(runtime::YamlConfigure::getProfileStr("", text), -1);
    EXPECT_EQ(runtime::YamlConfigure::getProfileStr(nullptr, "key", text), -1);
    EXPECT_EQ(runtime::YamlConfigure::getProfileStr("section", nullptr, text), -1);
    EXPECT_EQ(runtime::YamlConfigure::getProfileStr("", "key", text), -1);
    EXPECT_EQ(runtime::YamlConfigure::getProfileStr("section", "", text), -1);

    EXPECT_EQ(runtime::YamlConfigure::setProfileStr(nullptr, text), -1);
    EXPECT_EQ(runtime::YamlConfigure::setProfileStr("", text), -1);
    EXPECT_EQ(runtime::YamlConfigure::setProfileStr(nullptr, "key", text), -1);
    EXPECT_EQ(runtime::YamlConfigure::setProfileStr("section", nullptr, text), -1);
    EXPECT_EQ(runtime::YamlConfigure::setProfileStr("", "key", text), -1);
    EXPECT_EQ(runtime::YamlConfigure::setProfileStr("section", "", text), -1);
}

TEST(YamlConfigureTest, ListAndNodeApisRejectNullAndEmptySectionNamesEarly)
{
    std::list<DummyConfig> configs;
    DummyConfig cfg;

    EXPECT_EQ(runtime::YamlConfigure::getProfileList<DummyConfig>(nullptr, configs), -1);
    EXPECT_EQ(runtime::YamlConfigure::getProfileList<DummyConfig>("", configs), -1);
    EXPECT_EQ(runtime::YamlConfigure::getProfileNode<DummyConfig>(nullptr, cfg), -1);
    EXPECT_EQ(runtime::YamlConfigure::getProfileNode<DummyConfig>("", cfg), -1);
}
