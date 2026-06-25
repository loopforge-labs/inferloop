// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/utils/byte_order.h"

#include <bit>
#include <limits>

namespace runtime
{
    // IEEE-754 size constraints
    static_assert(sizeof(float) == 4 && sizeof(double) == 8, "Unexpected FP size");
    static_assert(std::numeric_limits<float>::is_iec559 &&
                      std::numeric_limits<double>::is_iec559,
                  "Require IEEE-754");

    // Integer byte-swap helper (prefer C++23). Uses if constexpr to avoid
    // spurious branch instantiations and integer promotion issues.
    template <class U>
    static inline U s_byteswap(U u) noexcept
    {
#if defined(__cplusplus) && __cplusplus >= 202302L
        return std::byteswap(u); // C++23 standard implementation
#else
        if constexpr (sizeof(U) == 4)
        {
            return static_cast<U>(runtime::ByteOrderSwap32(static_cast<std::uint32_t>(u)));
        }
        else
        {
            return static_cast<U>(runtime::ByteOrderSwap64(static_cast<std::uint64_t>(u)));
        }
#endif
    }

    void Htonx(float& f) noexcept
    {
#if defined(__cplusplus) && __cplusplus >= 202002L
        // C++20+: use std::bit_cast with compile-time endianness check
        if constexpr (std::endian::native == std::endian::little)
        {
            auto u = std::bit_cast<std::uint32_t>(f);
            u = s_byteswap(u);
            f = std::bit_cast<float>(u);
        }
#else
// Runtime endianness check; avoids hardcoding true
#ifdef RUNTIME_CORE_LITTLE_ENDIAN
// Use union on GCC/Clang for efficiency; fall back to memcpy elsewhere
#if defined(__GNUC__) || defined(__clang__)
        union
        {
            float f_val;
            std::uint32_t u_val;
        } conv = {f};
        conv.u_val = s_byteswap(conv.u_val);
        f = conv.f_val;
#else
        std::uint32_t u;
        std::memcpy(&u, &f, sizeof(u));
        u = s_byteswap(u);
        std::memcpy(&f, &u, sizeof(u));
#endif
#endif
#endif
    }

    void Ntohx(float& f) noexcept
    {
        Htonx(f);
    }

    void Htonx(double& f) noexcept
    {
#if defined(__cplusplus) && __cplusplus >= 202002L
        // C++20+: use std::bit_cast with compile-time endianness check
        if constexpr (std::endian::native == std::endian::little)
        {
            auto u = std::bit_cast<std::uint64_t>(f);
            u = s_byteswap(u);
            f = std::bit_cast<double>(u);
        }
#else
// Runtime endianness check; avoids hardcoding true
#ifdef RUNTIME_CORE_LITTLE_ENDIAN
// Use union on GCC/Clang for efficiency; fall back to memcpy elsewhere
#if defined(__GNUC__) || defined(__clang__)
        union
        {
            double f_val;
            std::uint64_t u_val;
        } conv = {f};
        conv.u_val = s_byteswap(conv.u_val);
        f = conv.f_val;
#else
        std::uint64_t u;
        std::memcpy(&u, &f, sizeof(u));
        u = s_byteswap(u);
        std::memcpy(&f, &u, sizeof(u));
#endif
#endif
#endif
    }

    void Ntohx(double& f) noexcept
    {
        Htonx(f);
    }
} // namespace runtime
