// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <charconv>
#include <list>
#include <string>

#include "runtime_core/export.h"

#include "runtime_core/log.h"
#include "runtime_core/container/runtime_string.h"

namespace runtime
{
    namespace detail
    {
        // Default section name for configuration
        constexpr const char* DEFAULT_SECTION = "sys_param";
    }
    
    class YamlConfigure
    {
    public:
        // Add [[nodiscard]] to all functions returning error codes
        template <typename T>
        [[nodiscard]] static std::int32_t getProfileInteger(const char* keyName, T& value) noexcept;

        template <typename T>
        [[nodiscard]] static std::int32_t getProfileInteger(const char* sectionName, const char* keyName, T& value) noexcept;

        template <typename T>
        [[nodiscard]] static std::int32_t setProfileInteger(const char* keyName, const T value) noexcept;

        template <typename T>
        [[nodiscard]] static std::int32_t setProfileInteger(const char* sectionName, const char* keyName, const T value) noexcept;

        [[nodiscard]] RUNTIME_CORE_EXPORT static std::int32_t getProfileStr(const char* keyName, RuntimeString& value) noexcept;
        [[nodiscard]] RUNTIME_CORE_EXPORT static std::int32_t getProfileStr(const char* sectionName, const char* keyName, RuntimeString& value) noexcept;

        [[nodiscard]] RUNTIME_CORE_EXPORT static std::int32_t setProfileStr(const char* keyName, const RuntimeString& value) noexcept;
        [[nodiscard]] RUNTIME_CORE_EXPORT static std::int32_t setProfileStr(const char* sectionName, const char* keyName, const RuntimeString& value) noexcept;

        [[nodiscard]] RUNTIME_CORE_EXPORT static std::string getConfigFileName() noexcept;

        template <typename T>
        [[nodiscard]] static std::int32_t getProfileList(const char* sectionName, std::list<T>& lstCfg) noexcept;

        template <typename T>
        [[nodiscard]] static std::int32_t getProfileNode(const char* sectionName, T& cfg) noexcept;
    };
} // namespace runtime

#include "runtime_core/configure/yaml_configure.inl"
