// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include <yaml-cpp/yaml.h>

#include "runtime_core/utils/string_utils.h"

#include "runtime_core/log.h"

template <typename T>
std::int32_t runtime::YamlConfigure::getProfileInteger(const char* keyName, T& value) noexcept
{
    // Validate input parameters
    if (RUNTIME_CORE_UNLIKELY(!keyName))
    {
        RUNTIME_CORE_RUN_INFO_LOG("getProfileInteger: null key name");
        return -1;
    }
    
    return getProfileInteger(detail::DEFAULT_SECTION, keyName, value);
}

template <typename T>
std::int32_t runtime::YamlConfigure::getProfileInteger(const char* sectionName, const char* keyName, T& value) noexcept
{
    static_assert(std::is_integral_v<T>, "getProfileInteger expects integral types");

    // Validate input parameters
    if (RUNTIME_CORE_UNLIKELY(!sectionName || !keyName))
    {
        RUNTIME_CORE_RUN_INFO_LOG("getProfileInteger: null section or key name");
        return -1;
    }
    
    if (RUNTIME_CORE_UNLIKELY(sectionName[0] == '\0' || keyName[0] == '\0'))
    {
        RUNTIME_CORE_RUN_INFO_LOG("getProfileInteger: empty section or key name");
        return -1;
    }

    RuntimeString s;
    if (getProfileStr(sectionName, keyName, s))
        return -1;
    if (s.isEmpty())
        return -1;

    const char* const begin = s.c_str();
    const char* const end = begin + s.Size();

    // std::from_chars validates unsigned input and avoids redundant parsing.
    T parsed{};
    auto res = std::from_chars(begin, end, parsed);
    if (res.ec != std::errc() || res.ptr != end)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("getProfileInteger: invalid integer format for [{}]::{}", sectionName, keyName);
        return -1;
    }

    value = parsed;
    return 0;
}

template <typename T>
std::int32_t runtime::YamlConfigure::setProfileInteger(const char* keyName, const T value) noexcept
{
    // Validate input parameters
    if (RUNTIME_CORE_UNLIKELY(!keyName))
    {
        RUNTIME_CORE_RUN_INFO_LOG("setProfileInteger: null key name");
        return -1;
    }
    
    return setProfileInteger(detail::DEFAULT_SECTION, keyName, value);
}

template <typename T>
std::int32_t runtime::YamlConfigure::setProfileInteger(const char* sectionName, const char* keyName, const T value) noexcept
{
    // Validate input parameters
    if (RUNTIME_CORE_UNLIKELY(!sectionName || !keyName))
    {
        RUNTIME_CORE_RUN_INFO_LOG("setProfileInteger: null section or key name");
        return -1;
    }
    
    if (RUNTIME_CORE_UNLIKELY(sectionName[0] == '\0' || keyName[0] == '\0'))
    {
        RUNTIME_CORE_RUN_INFO_LOG("setProfileInteger: empty section or key name");
        return -1;
    }
    
    RuntimeString s;
    s = value;
    return setProfileStr(sectionName, keyName, s);
}

template <typename T>
std::int32_t runtime::YamlConfigure::getProfileList(const char* sectionName, std::list<T>& configList) noexcept
{
    // Validate input parameters
    if (RUNTIME_CORE_UNLIKELY(!sectionName))
    {
        RUNTIME_CORE_RUN_INFO_LOG("getProfileList: null section name");
        return -1;
    }
    
    if (RUNTIME_CORE_UNLIKELY(sectionName[0] == '\0'))
    {
        RUNTIME_CORE_RUN_INFO_LOG("getProfileList: empty section name");
        return -1;
    }
    
    try
    {
        YAML::Node root = YAML::LoadFile(runtime::YamlConfigure::getConfigFileName());
        if (!root || !root[sectionName] || !root[sectionName].IsSequence())
            return -1;
        
        // Use temporary list for transactional semantics (all-or-nothing)
        std::list<T> tempList;
        for (const auto& ch : root[sectionName])
        {
            if (!ch.IsMap())
                return -1;
            T t;
            if (t.YamlDecode(ch))
                return -1;
            tempList.push_back(t);
        }
        
        // All succeeded - now commit to output list
        configList = std::move(tempList);
        return 0;
    }
    catch (const YAML::Exception& e)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("YAML error in getProfileList: {}", e.what());
        return -1;
    }
    catch (const std::exception& e)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Error in getProfileList: {}", e.what());
        return -1;
    }
    catch (...)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Unknown error in getProfileList");
        return -1;
    }
}

template <typename T>
std::int32_t runtime::YamlConfigure::getProfileNode(const char* sectionName, T& cfg) noexcept
{
    // Validate input parameters
    if (RUNTIME_CORE_UNLIKELY(!sectionName))
    {
        RUNTIME_CORE_RUN_INFO_LOG("getProfileNode: null section name");
        return -1;
    }
    
    if (RUNTIME_CORE_UNLIKELY(sectionName[0] == '\0'))
    {
        RUNTIME_CORE_RUN_INFO_LOG("getProfileNode: empty section name");
        return -1;
    }
    
    try
    {
        YAML::Node root = YAML::LoadFile(runtime::YamlConfigure::getConfigFileName());
        if (!root || !root[sectionName] || !root[sectionName].IsMap())
            return -1;
        return cfg.YamlDecode(root[sectionName]);
    }
    catch (const YAML::Exception& e)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("YAML error in getProfileNode: {}", e.what());
        return -1;
    }
    catch (const std::exception& e)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Error in getProfileNode: {}", e.what());
        return -1;
    }
    catch (...)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Unknown error in getProfileNode");
        return -1;
    }
}
