// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstring>

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"
#include "runtime_core/project_assert.h"

inline runtime::RuntimeStringView::RuntimeStringView() noexcept
    : m_pszData(nullptr)
    , m_size(0)
{
}

inline runtime::RuntimeStringView::RuntimeStringView(const char* psz, const std::size_t size) noexcept
    : m_pszData(psz)
    , m_size(psz != nullptr ? size : 0)
{
}

inline runtime::RuntimeStringView::RuntimeStringView(const char* psz) noexcept
    : m_pszData(psz)
    , m_size(psz != nullptr ? std::strlen(psz) : 0)
{
}

inline char runtime::RuntimeStringView::operator[](const std::size_t pos) const noexcept
{
    RUNTIME_CORE_ASSERT(pos < m_size);
    RUNTIME_CORE_ASSERT(m_pszData != nullptr);

    return m_pszData[pos];
}

inline char runtime::RuntimeStringView::At(const std::size_t pos) const noexcept
{
    if (RUNTIME_CORE_UNLIKELY(m_pszData == nullptr || pos >= m_size))
        return '\0';

    return m_pszData[pos];
}

inline bool runtime::RuntimeStringView::operator==(const RuntimeStringView& other) const noexcept
{
    if (m_size != other.m_size)
        return false;

    if (m_size == 0 || m_pszData == other.m_pszData)
        return true;

    if (m_pszData == nullptr || other.m_pszData == nullptr)
        return m_pszData == other.m_pszData;

    return std::memcmp(m_pszData, other.m_pszData, m_size) == 0;
}

inline char runtime::RuntimeStringView::Back() const noexcept
{
    // Check if the string is empty before accessing the last character
    return (m_size > 0 && m_pszData != nullptr) ? m_pszData[m_size - 1] : '\0';
}

constexpr const char* runtime::RuntimeStringView::c_str() const noexcept
{
    // c_str() guarantees a valid C-string (never nullptr)
    // This provides compatibility with code expecting null-terminated strings
    return m_pszData != nullptr ? m_pszData : "";
}

constexpr const char* runtime::RuntimeStringView::Data() const noexcept
{
    // Return raw pointer (may be nullptr) - consistent with std::string_view
    return m_pszData;
}

constexpr const char* runtime::RuntimeStringView::getBuffer() const noexcept
{
    // Return raw pointer (may be nullptr) - consistent with std::string_view
    return m_pszData;
}

constexpr std::size_t runtime::RuntimeStringView::Size() const noexcept
{
    return m_size;
}

constexpr std::size_t runtime::RuntimeStringView::getSize() const noexcept
{
    return m_size;
}

constexpr bool runtime::RuntimeStringView::isEmpty() const noexcept
{
    return m_size == 0;
}

constexpr const char* runtime::RuntimeStringView::data() const noexcept
{
    // Return the raw pointer view (may be nullptr)
    return m_pszData;
}

constexpr std::size_t runtime::RuntimeStringView::size() const noexcept
{
    return m_size;
}

constexpr bool runtime::RuntimeStringView::empty() const noexcept
{
    return m_size == 0;
}

inline bool runtime::RuntimeStringView::operator!=(const RuntimeStringView& other) const noexcept
{
    return !(*this == other);
}

inline bool runtime::RuntimeStringView::operator==(const char* psz) const noexcept
{
    // Handle null pointer case
    if (RUNTIME_CORE_UNLIKELY(psz == nullptr))
        return m_size == 0;

    // If this view has a null pointer, it can only equal an empty string
    if (RUNTIME_CORE_UNLIKELY(m_pszData == nullptr))
        return *psz == '\0';

    // Optimized: compare character-by-character to detect length mismatch early
    // This avoids a full strlen() pass when lengths differ
    for (std::size_t i = 0; i < m_size; ++i)
    {
        if (RUNTIME_CORE_UNLIKELY(psz[i] == '\0'))  // psz is shorter
            return false;
        if (RUNTIME_CORE_UNLIKELY(m_pszData[i] != psz[i]))  // content differs
            return false;
    }

    // Check if psz is longer than m_size
    return psz[m_size] == '\0';
}

inline bool runtime::RuntimeStringView::operator!=(const char* psz) const noexcept
{
    return !(*this == psz);
}

inline void runtime::RuntimeStringView::Assign(const char* src, const std::size_t len) noexcept
{
    m_pszData = src;
    // Consistent with constructor: if src is nullptr, size is 0
    m_size = (src != nullptr) ? len : 0;
}

inline void runtime::RuntimeStringView::assign(const char* src, const std::size_t len) noexcept
{
    Assign(src, len);
}

inline void runtime::RuntimeStringView::Clear()
{
    m_pszData = nullptr;
    m_size = 0;
}

inline void runtime::RuntimeStringView::clear()
{
    m_pszData = nullptr;
    m_size = 0;
}
