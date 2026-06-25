// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/configure/configure.h"

std::int32_t runtime::Config::getProfileStr(const char* keyName, RuntimeString& value) noexcept
{
    return runtime::YamlConfigure::getProfileStr(keyName, value);
}

std::int32_t runtime::Config::getProfileStr(const char* sectionName, const char* keyName, RuntimeString& value) noexcept
{
    return runtime::YamlConfigure::getProfileStr(sectionName, keyName, value);
}

std::int32_t runtime::Config::setProfileStr(const char* keyName, const RuntimeString& value) noexcept
{
    return runtime::YamlConfigure::setProfileStr(keyName, value);
}

std::int32_t runtime::Config::setProfileStr(const char* sectionName, const char* keyName, const RuntimeString& value) noexcept
{
    return runtime::YamlConfigure::setProfileStr(sectionName, keyName, value);
}
