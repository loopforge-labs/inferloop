// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>

#include <gtest/gtest.h>
#include <yaml-cpp/yaml.h>

#include "runtime_core/configure/yaml_bind_macros.h"
#include "runtime_core/configure/yaml_decode.h"

namespace
{
    struct SimpleYamlConfig
    {
        YAML_BIND_ATTR(number, text, flag)

        std::int32_t number{0};
        runtime::RuntimeString text;
        std::uint32_t flag{0};
    };
}

TEST(YamlDecodeTest, ScalarAndRuntimeStringValuesDecodeFromMap)
{
    const YAML::Node node = YAML::Load("{number: 42, text: inferloop, flag: 7}");

    std::int32_t number = 0;
    std::uint32_t flag = 0;
    runtime::RuntimeString text;

    ASSERT_EQ(runtime::YamlDecode(number, "number", node), 0);
    ASSERT_EQ(runtime::YamlDecode(text, "text", node), 0);
    ASSERT_EQ(runtime::YamlDecode(flag, "flag", node), 0);

    EXPECT_EQ(number, 42);
    EXPECT_EQ(flag, 7U);
    EXPECT_STREQ(text.c_str(), "inferloop");
}

TEST(YamlDecodeTest, RejectsMissingKeysNullNamesTypeMismatchesAndOverflow)
{
    const YAML::Node node = YAML::Load("{number: 42, text: inferloop}");

    std::int32_t number = 0;
    runtime::RuntimeString text;
    std::uint32_t unsignedValue = 0;

    EXPECT_EQ(runtime::YamlDecode(number, nullptr, node), -1);
    EXPECT_EQ(runtime::YamlDecode(number, "missing", node), -1);
    EXPECT_EQ(runtime::YamlDecode(unsignedValue, "number", YAML::Load("{number: -1}")), -1);
    EXPECT_EQ(runtime::YamlDecode(number, "number", YAML::Load("{number: [1, 2]}")), -1);
    EXPECT_EQ(runtime::YamlDecode(text, "text", YAML::Load("{text: [a, b]}")), -1);

    const YAML::Node huge = YAML::Load("{number: 9223372036854775807}");
    std::int32_t narrowed = 0;
    EXPECT_EQ(runtime::YamlDecode(narrowed, "number", huge), -1);
}

TEST(YamlDecodeTest, YamlBindAttrPopulatesStructAndFailsTransactionallyOnMissingField)
{
    const YAML::Node good = YAML::Load("{number: 11, text: bound, flag: 9}");
    SimpleYamlConfig config;
    ASSERT_EQ(config.YamlDecode(good), 0);
    EXPECT_EQ(config.number, 11);
    EXPECT_STREQ(config.text.c_str(), "bound");
    EXPECT_EQ(config.flag, 9U);

    const YAML::Node bad = YAML::Load("{number: 77, text: incomplete}");
    SimpleYamlConfig partial;
    partial.number = 5;
    partial.text = "seed";
    partial.flag = 6U;

    EXPECT_EQ(partial.YamlDecode(bad), -1);
    EXPECT_EQ(partial.number, 77);
    EXPECT_STREQ(partial.text.c_str(), "incomplete");
    EXPECT_EQ(partial.flag, 6U);
}
