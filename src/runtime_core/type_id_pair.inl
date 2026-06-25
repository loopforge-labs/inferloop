// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

inline constexpr runtime::TypeIdPair::TypeIdPair() noexcept
    : m_type(kInvalidType), m_id(kInvalidId)
{
}

inline constexpr runtime::TypeIdPair::TypeIdPair(std::uint16_t type, std::uint16_t id) noexcept
    : m_type(type), m_id(id)
{
}

inline constexpr bool runtime::TypeIdPair::operator<(const TypeIdPair& pr) const noexcept
{
    // Lexicographic ordering: Type takes precedence over ID
    if (m_type != pr.m_type)
        return m_type < pr.m_type;
    return m_id < pr.m_id;
}

inline constexpr bool runtime::TypeIdPair::operator==(const TypeIdPair& pr) const noexcept
{
    return m_type == pr.m_type && m_id == pr.m_id;
}

inline constexpr bool runtime::TypeIdPair::operator!=(const TypeIdPair& pr) const noexcept
{
    return !(*this == pr);
}

inline constexpr std::uint16_t runtime::TypeIdPair::getType() const noexcept
{
    return m_type;
}

inline constexpr std::uint16_t runtime::TypeIdPair::getID() const noexcept
{
    return m_id;
}

// Hash function implementation for std::unordered_map compatibility
inline constexpr std::size_t std::hash<runtime::TypeIdPair>::operator()(const runtime::TypeIdPair& pair) const noexcept
{
    // Combine Type (high 16 bits) and ID (low 16 bits) into a 32-bit hash
    // This provides excellent distribution for typical use cases
    return static_cast<std::size_t>(
        (static_cast<std::uint32_t>(pair.m_type) << 16) | pair.m_id);
}