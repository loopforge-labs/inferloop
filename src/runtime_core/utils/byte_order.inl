// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#ifdef RUNTIME_CORE_LITTLE_ENDIAN
// Use standard __cplusplus macro instead of undefined CPP_STANDARD
#if defined(__cplusplus) && __cplusplus >= 202302L // C++23

// Byte swap using C++23 standard library (more efficient/readable)
constexpr std::uint32_t runtime::ByteOrderSwap32(const std::uint32_t x) noexcept
{
    return std::byteswap(x);
}

constexpr std::uint64_t runtime::ByteOrderSwap64(const std::uint64_t x) noexcept
{
    return std::byteswap(x);
}
#else
// Manual byte swap implementation for pre-C++23
constexpr std::uint32_t runtime::ByteOrderSwap32(const std::uint32_t x) noexcept
{
    return ((x >> 24) & 0x000000FFUL) |
        ((x >> 8) & 0x0000FF00UL) |
        ((x << 8) & 0x00FF0000UL) |
        ((x << 24) & 0xFF000000UL);
}

constexpr std::uint64_t runtime::ByteOrderSwap64(const std::uint64_t x) noexcept
{
    return ((x >> 56) & 0x00000000000000FFULL) |
        ((x >> 40) & 0x000000000000FF00ULL) |
        ((x >> 24) & 0x0000000000FF0000ULL) |
        ((x >> 8) & 0x00000000FF000000ULL) |
        ((x << 8) & 0x000000FF00000000ULL) |
        ((x << 24) & 0x0000FF0000000000ULL) |
        ((x << 40) & 0x00FF000000000000ULL) |
        ((x << 56) & 0xFF00000000000000ULL);
}
#endif

inline void runtime::Htonx([[maybe_unused]] bool& b) noexcept
{
}

inline void runtime::Ntohx([[maybe_unused]] bool& b) noexcept
{
}

inline void runtime::Htonx([[maybe_unused]] std::int8_t& num) noexcept
{
}

inline void runtime::Ntohx([[maybe_unused]] std::int8_t& num) noexcept
{
}

inline void runtime::Htonx(std::int16_t& num) noexcept
{
    num = static_cast<std::int16_t>(htons(static_cast<std::uint16_t>(num)));
}

inline void runtime::Htonx(std::int32_t& num) noexcept
{
    num = static_cast<std::int32_t>(htonl(static_cast<std::uint32_t>(num)));
}

inline void runtime::Htonx(std::int64_t& num) noexcept
{
    num = static_cast<std::int64_t>(ByteOrderSwap64(static_cast<std::uint64_t>(num)));
}

inline void runtime::Ntohx(std::int16_t& num) noexcept
{
    num = static_cast<std::int16_t>(ntohs(static_cast<std::uint16_t>(num)));
}

inline void runtime::Ntohx(std::int32_t& num) noexcept
{
    num = static_cast<std::int32_t>(ntohl(static_cast<std::uint32_t>(num)));
}

inline void runtime::Ntohx(std::int64_t& num) noexcept
{
    num = static_cast<std::int64_t>(ByteOrderSwap64(static_cast<std::uint64_t>(num)));
}

inline void runtime::Htonx(std::uint16_t& num) noexcept
{
    num = htons(num);
}

inline void runtime::Htonx(std::uint32_t& num) noexcept
{
    num = htonl(num);
}

inline void runtime::Htonx(std::uint64_t& num) noexcept
{
    num = ByteOrderSwap64(num);
}

inline void runtime::Ntohx(std::uint16_t& num) noexcept
{
    num = ntohs(num);
}

inline void runtime::Ntohx(std::uint32_t& num) noexcept
{
    num = ntohl(num);
}

inline void runtime::Ntohx(std::uint64_t& num) noexcept
{
    num = ByteOrderSwap64(num);
}
#endif