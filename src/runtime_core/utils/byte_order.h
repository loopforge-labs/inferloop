// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <arpa/inet.h>
#include <bit>
#include <cstdint>

#include "runtime_core/export.h"

// Validate endian configuration at compile time.
#if !defined(RUNTIME_CORE_LITTLE_ENDIAN) && !defined(RUNTIME_CORE_BIG_ENDIAN)
#error "Byte-order macros not defined. Ensure interface target project::platform defines RUNTIME_CORE_LITTLE_ENDIAN or RUNTIME_CORE_BIG_ENDIAN."
#endif
#if defined(RUNTIME_CORE_LITTLE_ENDIAN) && defined(RUNTIME_CORE_BIG_ENDIAN)
#error "Both RUNTIME_CORE_LITTLE_ENDIAN and RUNTIME_CORE_BIG_ENDIAN are defined. Define exactly one."
#endif

#if defined(__cplusplus) && __cplusplus >= 202002L
#if defined(RUNTIME_CORE_LITTLE_ENDIAN)
static_assert(std::endian::native == std::endian::little, "Mismatch: build-time says LITTLE endian but std::endian reports otherwise");
#elif defined(RUNTIME_CORE_BIG_ENDIAN)
static_assert(std::endian::native == std::endian::big, "Mismatch: build-time says BIG endian but std::endian reports otherwise");
#endif
#endif

#if defined(RUNTIME_CORE_LITTLE_ENDIAN)

#define RUNTIME_CORE_HTONX(x) runtime::Htonx(x)
#define RUNTIME_CORE_NTOHX(x) runtime::Ntohx(x)

namespace runtime
{
    constexpr std::uint32_t ByteOrderSwap32(const std::uint32_t x) noexcept;
    constexpr std::uint64_t ByteOrderSwap64(const std::uint64_t x) noexcept;

    void Htonx(bool& b) noexcept;
    void Ntohx(bool& b) noexcept;

    void Htonx(std::int8_t& num) noexcept;
    void Ntohx(std::int8_t& num) noexcept;

    void Htonx(std::int16_t& num) noexcept;
    void Ntohx(std::int16_t& num) noexcept;

    void Htonx(std::int32_t& num) noexcept;
    void Ntohx(std::int32_t& num) noexcept;

    void Htonx(std::int64_t& num) noexcept;
    void Ntohx(std::int64_t& num) noexcept;

    void Htonx(std::uint16_t& num) noexcept;
    void Ntohx(std::uint16_t& num) noexcept;

    void Htonx(std::uint32_t& num) noexcept;
    void Ntohx(std::uint32_t& num) noexcept;

    void Htonx(std::uint64_t& num) noexcept;
    void Ntohx(std::uint64_t& num) noexcept;

    RUNTIME_CORE_EXPORT void Htonx(float& f) noexcept;
    RUNTIME_CORE_EXPORT void Ntohx(float& f) noexcept;

    RUNTIME_CORE_EXPORT void Htonx(double& f) noexcept;
    RUNTIME_CORE_EXPORT void Ntohx(double& f) noexcept;
} // namespace runtime

#include "runtime_core/utils/byte_order.inl"
#else
#define RUNTIME_CORE_HTONX(x) ((void)0)
#define RUNTIME_CORE_NTOHX(x) ((void)0)
#endif
