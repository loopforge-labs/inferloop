// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>
#pragma once

#include <algorithm>
#include <charconv>
#include <cstring>
#include <memory>

#include "runtime_core/export.h"

/**
 * @file string_utils.h
 * @brief Safe and efficient string manipulation utilities for embedded/network systems
 *
 * This module provides memory-safe, high-performance string operations optimized for
 * embedded and network applications. All functions are designed to prevent buffer
 * overflows and provide predictable behavior.
 *
 * @note All functions are thread-safe and exception-safe (noexcept)
 * @warning Always validate buffer sizes before calling these functions
 */

namespace runtime
{
    /**
     * @brief Checks if a character is a whitespace character
     *
     * Recognizes standard ASCII whitespace characters: space, tab, vertical tab,
     * form feed, carriage return, and newline. Optimized for high-frequency usage.
     *
     * @param c Character to test
     * @return true if character is whitespace, false otherwise
     * @note This function is constexpr and can be evaluated at compile time
     * @complexity O(1) - constant time using optimized bit operations
     */
    constexpr bool isSpace(char c) noexcept;

    /**
     * @brief Safely compares two memory regions for equality
     *
     * Performs efficient memory comparison with proper null pointer handling.
     * Zero-length strings are considered equal regardless of pointer values.
     *
     * @param psz1 First string buffer (can be null if n1 == 0)
     * @param n1   Length of first string
     * @param psz2 Second string buffer (can be null if n2 == 0)
     * @param n2   Length of second string
     * @return true if strings are equal, false otherwise
     * @note Handles null pointers safely for zero-length comparisons
     */
    RUNTIME_CORE_EXPORT bool isStringEqual(const char* psz1, std::size_t n1, const char* psz2, std::size_t n2) noexcept;

    /**
     * @brief Converts numeric value to string representation
     *
     * Thread-safe conversion supporting all arithmetic types. Uses optimized
     * std::to_chars when available (C++17 for integers, C++20 for floating point).
     *
     * @tparam T Arithmetic type (integer or floating point)
     * @param str Output buffer (must not be null)
     * @param len Buffer size (must be > 0)
     * @param num Value to convert
     * @return Number of characters written (excluding null terminator), 0 on error
     * @warning Buffer must be large enough to hold result; this function does NOT append a null terminator
     * @note This function does NOT append a null terminator; caller may add one if needed
     */
    template <typename T>
    [[nodiscard]] std::enable_if_t<std::is_arithmetic_v<T>, std::size_t>
    Itoa(char* str, const std::size_t len, T num) noexcept;

    /**
     * @brief Converts string to numeric value
     *
     * Safe string-to-number conversion with comprehensive error handling.
     * Sets output to zero on any conversion error.
     *
     * @tparam T Arithmetic type (integer or floating point)
     * @param num Output variable for converted value
     * @param str Input string buffer (must not be null unless len == 0)
     * @param len Length of input string
     * @note Sets num to 0 on any error (null pointer, invalid format, overflow)
     */
    template <typename T>
    std::enable_if_t<std::is_arithmetic_v<T>, void>
    Atoi(T& num, const char* str, const std::size_t len) noexcept;

    /**
     * @brief Calculates number of characters needed to represent an integer
     *
     * Optimized digit counting using binary search for minimal comparisons.
     * Handles sign and all edge cases including minimum values.
     *
     * @tparam T Integral type
     * @param num Number to analyze
     * @return Character count needed (including negative sign if applicable)
     * @complexity O(1) - uses optimized binary search, not iterative division
     */
    template <typename T>
    [[nodiscard]] std::enable_if_t<std::is_integral_v<T>, std::size_t>
    getNumLength(T num) noexcept;

    /**
     * @brief Converts string to boolean value
     *
     * Recognizes common boolean representations case-insensitively:
     * - "true", "yes", "on", "1" -> true
     * - "false", "no", "off", "0" -> false
     * - Other non-empty strings -> true
     *
     * @param b Output boolean variable
     * @param str Input string buffer (must not be null unless len == 0)
     * @param len Length of input string
     */
    void Atoi(bool& b, const char* str, std::size_t len) noexcept;
} // namespace runtime

#include "runtime_core/utils/string_utils.inl"
