// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

// yaml bind macros
#pragma once

#include "runtime_core/project_macros.h"

#include "runtime_core/configure/yaml_decode.h"

#define YAML_PP_STRINGIZE(x) RUNTIME_CORE_PP_STRINGIZE(x)

#define YAML_DECODE(yaml_attr)                                       \
    if (runtime::YamlDecode(yaml_attr, YAML_PP_STRINGIZE(yaml_attr), n)) \
    {                                                                \
        return -1;                                                   \
    }

#define YAML_DECODE_FOREACH(...) RUNTIME_CORE_FOR_EACH(YAML_DECODE, __VA_ARGS__)

#define YAML_BIND_ATTR(...)                                               \
    template <typename YAML_NODE>                                         \
    std::int32_t YamlDecode([[maybe_unused]] const YAML_NODE& n) noexcept \
    {                                                                     \
        YAML_DECODE_FOREACH(__VA_ARGS__)                                  \
        return 0;                                                         \
    }
