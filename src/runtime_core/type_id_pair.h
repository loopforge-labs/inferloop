// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstdint>

#include "runtime_core/comm_def.h"

namespace runtime
{
    /**
     * @brief Lightweight pair of Type and ID, commonly used as map keys
     *
     * This class represents a composite identifier consisting of a type (16-bit)
     * and an ID (16-bit). It provides efficient comparison operators and is
     * optimized for use in both ordered containers (std::map) and unordered
     * containers (std::unordered_map via std::hash specialization).
     */
    class TypeIdPair
    {
    public:
        constexpr TypeIdPair() noexcept;
        constexpr TypeIdPair(std::uint16_t type, std::uint16_t id) noexcept;
        constexpr TypeIdPair(const TypeIdPair& rTypeIDPair) = default;

        TypeIdPair& operator=(const TypeIdPair& rTypeIDPair) = default;

        // Lexicographic comparison: compares Type first, then ID
        constexpr bool operator<(const TypeIdPair& pr) const noexcept;
        constexpr bool operator==(const TypeIdPair& pr) const noexcept;
        constexpr bool operator!=(const TypeIdPair& pr) const noexcept;

        // Accessors for const members
        constexpr std::uint16_t getType() const noexcept;
        constexpr std::uint16_t getID() const noexcept;

        std::uint16_t m_type;
        std::uint16_t m_id;
    };
} // namespace runtime

// The trimmed tree keeps a single flat-hash backend that uses std::hash.
namespace std {
    template <>
    struct hash<runtime::TypeIdPair>
    {
        constexpr std::size_t operator()(const runtime::TypeIdPair& pair) const noexcept;
    };
} // namespace std

#include "runtime_core/type_id_pair.inl"
