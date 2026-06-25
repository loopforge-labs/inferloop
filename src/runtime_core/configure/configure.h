// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <list>

#include "runtime_core/export.h"

#include "runtime_core/container/runtime_string.h"

namespace runtime
{
    namespace Config
    {
        template <typename T>
        [[nodiscard]] std::int32_t getProfileInteger(const char* keyName, T& value) noexcept;

        template <typename T>
        [[nodiscard]] std::int32_t getProfileInteger(const char* sectionName, const char* keyName, T& value) noexcept;

        [[nodiscard]] RUNTIME_CORE_EXPORT std::int32_t getProfileStr(const char* keyName, RuntimeString& value) noexcept;
        [[nodiscard]] RUNTIME_CORE_EXPORT std::int32_t getProfileStr(const char* sectionName, const char* keyName, RuntimeString& value) noexcept;

        template <typename T>
        [[nodiscard]] std::int32_t setProfileInteger(const char* keyName, T value) noexcept;

        template <typename T>
        [[nodiscard]] std::int32_t setProfileInteger(const char* sectionName, const char* keyName, const T value) noexcept;

        [[nodiscard]] RUNTIME_CORE_EXPORT std::int32_t setProfileStr(const char* keyName, const RuntimeString& value) noexcept;
        [[nodiscard]] RUNTIME_CORE_EXPORT std::int32_t setProfileStr(const char* sectionName, const char* keyName, const RuntimeString& value) noexcept;

        template <typename T>
        [[nodiscard]] std::int32_t getProfileList(const char* sectionName, std::list<T>& lstCfg) noexcept;

        template <typename T>
        [[nodiscard]] std::int32_t getProfileNode(const char* sectionName, T& cfg) noexcept;
    } // namespace Config
} // namespace runtime
#include "runtime_core/configure/configure.inl"
