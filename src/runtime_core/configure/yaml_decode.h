// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <yaml-cpp/yaml.h>
#include "runtime_core/container/runtime_string.h"

namespace runtime
{
    [[nodiscard]] std::int32_t YamlDecode(std::int32_t& attr, const char* attrName, const YAML::Node& node) noexcept;
    [[nodiscard]] std::int32_t YamlDecode(std::int64_t& attr, const char* attrName, const YAML::Node& node) noexcept;
    [[nodiscard]] std::int32_t YamlDecode(std::uint32_t& attr, const char* attrName, const YAML::Node& node) noexcept;
    [[nodiscard]] std::int32_t YamlDecode(std::uint64_t& attr, const char* attrName, const YAML::Node& node) noexcept;
    [[nodiscard]] std::int32_t YamlDecode(runtime::RuntimeString& attr, const char* attrName, const YAML::Node& node) noexcept;

    template <typename VALUE_TYPE>
    [[nodiscard]] std::int32_t YamlDecodeImpl(VALUE_TYPE& attr, const char* attrName, const YAML::Node& n) noexcept;
} // namespace runtime

#include "runtime_core/configure/yaml_decode.inl"
