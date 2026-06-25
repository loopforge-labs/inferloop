// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

template <typename VALUE_TYPE>
std::int32_t runtime::YamlDecodeImpl(VALUE_TYPE& attr, const char* attrName, const YAML::Node& node) noexcept
{
    // Validate input parameters
    if (RUNTIME_CORE_UNLIKELY(!attrName))
    {
        return -1;
    }
    
    try
    {
        if (!node || !node.IsMap())
            return -1;
        YAML::Node ch = node[attrName];
        if (!ch)
            return -1;

        if constexpr (std::is_same_v<VALUE_TYPE, runtime::RuntimeString>)
        {
            if (!ch.IsScalar())
                return -1;
            auto s = ch.as<std::string>();
            // Pass length to avoid strlen() call
            attr.Assign(s.c_str(), s.size());
            // Note: RuntimeString::Assign() may fail silently on allocation failure,
            // but this is handled by RuntimeString's internal error logging
            return 0;
        }
        else if constexpr (std::is_integral_v<VALUE_TYPE>)
        {
            if (!ch.IsScalar())
                return -1;
            using ParseType = std::conditional_t<std::is_signed_v<VALUE_TYPE>, long long, unsigned long long>;
            ParseType tmp{};
            // Removed redundant inner try-catch (outer catch handles all)
            tmp = ch.as<ParseType>();
            
            // range check
            if constexpr (std::is_signed_v<VALUE_TYPE>)
            {
                if (tmp < static_cast<long long>(std::numeric_limits<VALUE_TYPE>::min()) || tmp > static_cast<long long>(std::numeric_limits<VALUE_TYPE>::max()))
                    return -1;
                attr = static_cast<VALUE_TYPE>(tmp);
            }
            else
            {
                if (tmp > static_cast<unsigned long long>(std::numeric_limits<VALUE_TYPE>::max()))
                    return -1;
                attr = static_cast<VALUE_TYPE>(tmp);
            }
            return 0;
        }
        else
        {
            return -1;
        }
    }
    catch (...)
    {
    }
    return -1;
}

inline std::int32_t runtime::YamlDecode(std::int32_t& attr, const char* attrName, const YAML::Node& node) noexcept
{
    return YamlDecodeImpl(attr, attrName, node);
}

inline std::int32_t runtime::YamlDecode(std::int64_t& attr, const char* attrName, const YAML::Node& node) noexcept
{
    return YamlDecodeImpl(attr, attrName, node);
}

inline std::int32_t runtime::YamlDecode(std::uint32_t& attr, const char* attrName, const YAML::Node& node) noexcept
{
    return YamlDecodeImpl(attr, attrName, node);
}

inline std::int32_t runtime::YamlDecode(std::uint64_t& attr, const char* attrName, const YAML::Node& node) noexcept
{
    return YamlDecodeImpl(attr, attrName, node);
}

inline std::int32_t runtime::YamlDecode(runtime::RuntimeString& attr, const char* attrName, const YAML::Node& node) noexcept
{
    return YamlDecodeImpl(attr, attrName, node);
}
