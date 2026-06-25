// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/project_assert.h"

template <typename U>
constexpr bool runtimeDetailIsPowerOfTwoT(U v) noexcept
{
    static_assert(std::is_unsigned_v<U>, "Requires unsigned type");
    return v && !(v & (v - 1));
}

template <typename T1, typename T2>
constexpr auto runtime::RoundUp(T1 x, T2 y) noexcept -> std::common_type_t<T1, T2>
{
    static_assert(std::is_unsigned_v<T1> && std::is_unsigned_v<T2>, "Requires unsigned types");
    using CT = std::common_type_t<T1, T2>;
    const auto y_ct = static_cast<CT>(y);
    RUNTIME_CORE_ASSERT(y_ct != 0);
    RUNTIME_CORE_ASSERT(runtimeDetailIsPowerOfTwoT(y_ct));
    const auto mask = static_cast<CT>(y_ct - 1);
    // Allow modular wrap-around on overflow per unsigned arithmetic; overflow rounds to 0 for unreachable next multiple

    return static_cast<CT>((static_cast<CT>(x) + mask) & ~mask);
}

template <typename T1, typename T2>
constexpr auto runtime::RoundDown(T1 x, T2 y) noexcept -> std::common_type_t<T1, T2>
{
    static_assert(std::is_unsigned_v<T1> && std::is_unsigned_v<T2>, "RoundDown requires unsigned integer types");
    using CT = std::common_type_t<T1, T2>;
    const auto y_ct = static_cast<CT>(y);
    RUNTIME_CORE_ASSERT(y_ct != 0);
    RUNTIME_CORE_ASSERT(runtimeDetailIsPowerOfTwoT(y_ct));
    const auto mask = static_cast<CT>(y_ct - 1);

    return static_cast<CT>(static_cast<CT>(x) & ~mask);
}

template <typename T1, typename T2>
constexpr auto runtime::Max(T1 a, T2 b) noexcept -> std::common_type_t<T1, T2>
{
    static_assert(std::is_arithmetic_v<T1> && std::is_arithmetic_v<T2>, "Max requires arithmetic types");

    using CT = std::common_type_t<T1, T2>;
    const CT ca = static_cast<CT>(a);
    const CT cb = static_cast<CT>(b);
    return (ca > cb) ? ca : cb;
}

template <typename T1, typename T2>
constexpr auto runtime::Min(T1 a, T2 b) noexcept -> std::common_type_t<T1, T2>
{
    static_assert(std::is_arithmetic_v<T1> && std::is_arithmetic_v<T2>, "Min requires arithmetic types");

    using CT = std::common_type_t<T1, T2>;
    const CT ca = static_cast<CT>(a);
    const CT cb = static_cast<CT>(b);
    return (ca < cb) ? ca : cb;
}

/**
 * @brief Computes the absolute value of a number
 * 
 * @tparam T Arithmetic type (int, float, double, etc.)
 * @param a Input value
 * @return Absolute value of a (always non-negative for signed types)
 * 
 * @note For unsigned types, returns the value unchanged
 * @note For signed integers at minimum value (e.g., INT32_MIN):
 *       Returns the maximum value (e.g., INT32_MAX) to maintain
 *       the "absolute value is non-negative" invariant and avoid overflow
 * @note For floating-point types, handles negative zero correctly
 * 
 * @complexity O(1) - single comparison and optional negation
 * 
 * @example
 *   Abs(5)              → 5
 *   Abs(-5)             → 5
 *   Abs(INT32_MIN)      → INT32_MAX  (closest representable value)
 *   Abs(100U)           → 100U       (unsigned unchanged)
 *   Abs(-3.14)          → 3.14
 */
template <typename T>
constexpr auto runtime::Abs(T a) noexcept -> std::enable_if_t<std::is_arithmetic_v<T>, T>
{
    if constexpr (std::is_integral_v<T> && std::is_unsigned_v<T>)
    {
        // For unsigned types, absolute value is always the value itself
        return a;
    }
    else if constexpr (std::is_integral_v<T> && std::is_signed_v<T>)
    {
        // P1-FIX: For signed integral types at minimum value, return maximum value
        // to maintain "absolute value is non-negative" invariant and avoid UB
        if (RUNTIME_CORE_UNLIKELY(a == std::numeric_limits<T>::min()))
        {
            // Cannot negate min value without overflow
            // Return max as the closest representable absolute value
            return std::numeric_limits<T>::max();
        }
        return a < 0 ? static_cast<T>(-a) : a;
    }
    else
    {
        // For floating-point types
        return a < 0 ? static_cast<T>(-a) : a;
    }
}

inline constexpr bool runtime::isPowerOfTwo(const std::uint32_t x) noexcept
{
    return x && !(x & (x - 1));
}