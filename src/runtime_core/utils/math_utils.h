// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <limits>
#include <type_traits>

#include "runtime_core/export.h"

namespace runtime
{
    template <typename T1, typename T2>
    [[nodiscard]] constexpr auto RoundUp(T1 x, T2 y) noexcept -> std::common_type_t<T1, T2>;

    template <typename T1, typename T2>
    [[nodiscard]] constexpr auto RoundDown(T1 x, T2 y) noexcept -> std::common_type_t<T1, T2>;

    template <typename T1, typename T2>
    [[nodiscard]] constexpr auto Max(T1 a, T2 b) noexcept -> std::common_type_t<T1, T2>;

    template <typename T1, typename T2>
    [[nodiscard]] constexpr auto Min(T1 a, T2 b) noexcept -> std::common_type_t<T1, T2>;

    template <typename T>
    [[nodiscard]] constexpr auto Abs(T a) noexcept -> std::enable_if_t<std::is_arithmetic_v<T>, T>;

    /**
     * @brief Checks if a number is a power of two
     * 
     * @param x Value to check
     * @return true if x is a power of two (1, 2, 4, 8, 16, ...), false otherwise
     * 
     * @note Returns false for x == 0
     * @note Uses bit-manipulation trick: x && !(x & (x-1))
     * 
     * @complexity O(1) - single bitwise AND operation
     * 
     * @example
     *   isPowerOfTwo(0)  → false
     *   isPowerOfTwo(1)  → true  (2^0)
     *   isPowerOfTwo(2)  → true  (2^1)
     *   isPowerOfTwo(3)  → false
     *   isPowerOfTwo(16) → true  (2^4)
     */
    [[nodiscard]] constexpr bool isPowerOfTwo(std::uint32_t x) noexcept;
    [[nodiscard]] RUNTIME_CORE_EXPORT std::uint32_t NextPowerOfTwo(std::uint32_t) noexcept;
    [[nodiscard]] RUNTIME_CORE_EXPORT std::uint32_t Log2OfPowerOfTwo(std::uint32_t n) noexcept;
} // namespace runtime
#include "runtime_core/utils/math_utils.inl"
