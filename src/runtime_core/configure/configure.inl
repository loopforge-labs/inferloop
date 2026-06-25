// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/configure/yaml_configure.h"
#include "runtime_core/configure/yaml_bind_macros.h"
#define CFG_BIND_ATTR YAML_BIND_ATTR
namespace runtime
{
    using ConfigureImpl = YamlConfigure;
}

template <typename T>
std::int32_t runtime::Config::getProfileInteger(const char* keyName, T& value) noexcept
{
    return runtime::YamlConfigure::getProfileInteger(keyName, value);
}

template <typename T>
std::int32_t runtime::Config::getProfileInteger(const char* sectionName, const char* keyName, T& value) noexcept
{
    return runtime::YamlConfigure::getProfileInteger(sectionName, keyName, value);
}

template <typename T>
std::int32_t runtime::Config::setProfileInteger(const char* keyName, const T value) noexcept
{
    return runtime::YamlConfigure::setProfileInteger(keyName, value);
}

template <typename T>
std::int32_t runtime::Config::setProfileInteger(const char* sectionName, const char* keyName, const T value) noexcept
{
    return runtime::YamlConfigure::setProfileInteger(sectionName, keyName, value);
}

template <typename T>
std::int32_t runtime::Config::getProfileList(const char* sectionName, std::list<T>& lstCfg) noexcept
{
    return runtime::ConfigureImpl::getProfileList(sectionName, lstCfg);
}

template <typename T>
std::int32_t runtime::Config::getProfileNode(const char* sectionName, T& cfg) noexcept
{
    return runtime::ConfigureImpl::getProfileNode(sectionName, cfg);
}
