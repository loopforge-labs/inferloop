// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstddef>
#include <string_view>

#include <fmt/format.h>

#include "runtime_core/export.h"


namespace runtime
{
    class RUNTIME_CORE_EXPORT RuntimeStringView
    {
    public:
        RuntimeStringView() noexcept;
        RuntimeStringView(const char* psz, const std::size_t size) noexcept;
        explicit RuntimeStringView(const char* psz) noexcept; // from null-terminated C string

        RuntimeStringView(const RuntimeStringView& other) = default;
        RuntimeStringView(RuntimeStringView&&) = default;
        RuntimeStringView& operator=(const RuntimeStringView&) = delete;
        RuntimeStringView& operator=(RuntimeStringView&&) = delete;

        void Assign(const char* src, const std::size_t len) noexcept;
        void assign(const char* src, const std::size_t len) noexcept;
        void Clear();
        void clear();

        [[nodiscard]] char Back() const noexcept;
        [[nodiscard]] constexpr const char* c_str() const noexcept;    // standard string view API
        [[nodiscard]] constexpr const char* data() const noexcept;     // standard string view API
        [[nodiscard]] constexpr const char* Data() const noexcept;
        [[nodiscard]] constexpr const char* getBuffer() const noexcept; // project-specific accessor
        [[nodiscard]] constexpr std::size_t Size() const noexcept;
        [[nodiscard]] constexpr std::size_t getSize() const noexcept;
        [[nodiscard]] constexpr std::size_t size() const noexcept;     // standard string view API
        [[nodiscard]] constexpr bool isEmpty() const noexcept;
        [[nodiscard]] constexpr bool empty() const noexcept;           // standard string view API

        char operator[](std::size_t pos) const noexcept;
        char At(std::size_t pos) const noexcept;

        bool operator==(const RuntimeStringView& other) const noexcept;
        bool operator!=(const RuntimeStringView& other) const noexcept;
        bool operator==(const char* psz) const noexcept;
        bool operator!=(const char* psz) const noexcept;

    private:
        const char* m_pszData;
        std::size_t m_size;
    };
} // namespace runtime
namespace fmt
{
    template <>
    struct formatter<runtime::RuntimeStringView> : formatter<std::string_view>
    {
        template <typename FormatContext>
        auto format(const runtime::RuntimeStringView& view, FormatContext& ctx) const
        {
            return formatter<std::string_view>::format(std::string_view(view.data(), view.size()), ctx);
        }
    };
} // namespace fmt
#include "runtime_core/container/runtime_string_view.inl"
