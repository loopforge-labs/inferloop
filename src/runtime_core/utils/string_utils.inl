// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

/**
 * @brief Optimized whitespace detection
 *
 * Uses a lookup table approach for O(1) constant-time whitespace detection.
 *
 * Recognized whitespace characters (custom set for this project):
 * - 0x20 (32):  Space ' '
 * - 0x09 (9):   Horizontal tab '\t'
 * - 0x0B (11):  Vertical tab '\v'
 * 
 * @note This is a CUSTOM whitespace definition for project-specific needs.
 *       It intentionally does NOT include '\n', '\r', '\f' unlike std::isspace.
 *       This design is verified by existing unit tests and should be preserved.
 */
constexpr bool runtime::isSpace(const char c) noexcept
{
    // Convert to unsigned to handle potential negative char values safely
    const unsigned char uc = static_cast<unsigned char>(c);

    // Custom whitespace definition: only space, horizontal tab, and vertical tab
    switch (uc)
    {
        case ' ':  // 0x20 (32)  - Space
        case '\t': // 0x09 (9)   - Horizontal tab
        case '\v': // 0x0B (11)  - Vertical tab
            return true;
        default:
            return false;
    }
}

/**
 * Converts a numeric value to its string representation.
 *
 * @param str     Output buffer for the string representation
 * @param len    Length of the output buffer
 * @param num     Numeric value to convert
 * @return        Number of characters written (excluding null terminator), or 0 on error
 */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-truncation"
#endif

template <typename T>
std::enable_if_t<std::is_arithmetic_v<T>, std::size_t>
runtime::Itoa(char* str, const std::size_t len, const T num) noexcept
{
    // Validate input parameters
    if (len == 0 || !str)
    {
        return 0;
    }

    // Handle integral types with std::to_chars (available in both C++17 and C++20)
    if constexpr (std::is_integral_v<T>)
    {
        auto [ptr, ec] = std::to_chars(str, str + len, num);
        if (ec == std::errc())
        {
            return static_cast<std::size_t>(ptr - str);
        }

        // Fallback on conversion failure
        *str = '\0';
        return 0;
    }
    // Handle floating point types
    else if constexpr (std::is_floating_point_v<T>)
    {
        // Unconditionally attempt std::to_chars; fallback to snprintf on error
        if (len < 2)
        {
            if (len > 0)
            {
                str[0] = '\0';
            }
            return 0;
        }

        auto [ptr, ec] = std::to_chars(str, str + len - 1, num, std::chars_format::general);
        if (ec == std::errc())
        {
            *ptr = '\0';
            return static_cast<std::size_t>(ptr - str);
        }

        // Use appropriate precision for each floating-point type
        int result;
        if constexpr (std::is_same_v<T, float>)
        {
            // %.9g provides full precision for IEEE-754 single precision (7 decimal digits + margin)
            result = std::snprintf(str, len, "%.9g", static_cast<double>(num));
        }
        else if constexpr (std::is_same_v<T, double>)
        {
            // %.17g provides full precision for IEEE-754 double precision (15 decimal digits + margin)
            result = std::snprintf(str, len, "%.17g", num);
        }
        else  // long double
        {
            // %.21Lg provides full precision for extended precision (18-19 decimal digits + margin)
            result = std::snprintf(str, len, "%.21Lg", num);
        }

        if (result < 0)
        {
            str[0] = '\0';
            return 0;
        }
        if (static_cast<std::size_t>(result) >= len)
        {
            // Truncated; ensure termination and report max writable size
            str[len - 1] = '\0';
            return len - 1;
        }
        return static_cast<std::size_t>(result);
    }
}

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

/**
 * Converts a string to numeric value
 *
 * @param num   [out] Destination for the converted value
 * @param str   [in]  Source string to convert
 * @param len  [in]  Length of the source string
 */
template <typename T>
std::enable_if_t<std::is_arithmetic_v<T>, void>
runtime::Atoi(T& num, const char* str, const std::size_t len) noexcept
{
    // Always validate input parameters
    if (!str || len == 0)
    {
        num = 0;
        return;
    }

    // Handle integral types with std::from_chars (available in both C++17 and C++20)
    if constexpr (std::is_integral_v<T>)
    {
        auto result = std::from_chars(str, str + len, num);
        if (result.ec != std::errc() || result.ptr != (str + len))
        {
            num = 0;
        }
    }
    // Handle floating point types
    else if constexpr (std::is_floating_point_v<T>)
    {
#if defined(HAVE_CHARCONV_FLOAT)
        auto result = std::from_chars(str, str + len, num);
        if (result.ec != std::errc() || result.ptr != (str + len))
        {
            num = 0;
        }
#else
        // Increase stack buffer size to cover most practical cases
        // Reduces heap allocation frequency for typical float string lengths
        constexpr std::size_t STACK_BUFFER_SIZE = 256;  // Increased from 64
        char stack_buffer[STACK_BUFFER_SIZE];
        std::unique_ptr<char[]> heap_buffer;  // Better exception safety than std::vector
        const char* cstr = nullptr;
        
        if (len < STACK_BUFFER_SIZE)
        {
            // Use stack buffer (fast path)
            std::copy_n(str, len, stack_buffer);
            stack_buffer[len] = '\0';
            cstr = stack_buffer;
        }
        else
        {
            // Heap allocation only for very long strings (rare case)
            heap_buffer = std::make_unique<char[]>(len + 1);
            std::copy_n(str, len, heap_buffer.get());
            heap_buffer[len] = '\0';
            cstr = heap_buffer.get();
        }

        char* endptr = nullptr;
        errno = 0; // Reset errno before calling strtod
        double val = strtod(cstr, &endptr);

        // Check for conversion errors: incorrect format or overflow
        // Note: endptr should point to the null terminator for complete conversion
        if (endptr != cstr + len || errno == ERANGE)
        {
            num = 0;
        }
        else
        {
            num = static_cast<T>(val);
        }
#endif
    }
}

/**
 * Calculate the number of characters needed to represent an integer as a string.
 * Uses an optimized binary search approach to minimize comparisons.
 *
 * @tparam T An integral type (int, long, etc.)
 * @param num The number to calculate digit length for
 * @return The number of characters needed (including negative sign if applicable)
 */
template <typename T>
std::enable_if_t<std::is_integral_v<T>, std::size_t>
runtime::getNumLength(T num) noexcept
{
    // Handle special case for zero
    if (num == 0)
        return 1;

    // Handle negative numbers for signed types
    bool is_negative = false;
    if constexpr (std::is_signed_v<T>)
    {
        if (num < 0)
        {
            is_negative = true;

            // Special handling for minimum value to avoid overflow when negating
            if (num == std::numeric_limits<T>::min())
            {
                // Safe handling: use type traits to get the corresponding unsigned type
                using U = std::make_unsigned_t<T>;
                // For two's complement representation, |min| = 2^(n-1)
                // where n is the number of bits. This can be represented safely in unsigned type.
                constexpr U abs_min = static_cast<U>(1) << (sizeof(T) * 8 - 1);

                // Count digits of the absolute value using the safe unsigned value
                std::size_t digits = 0;
                U temp = abs_min;
                while (temp > 0)
                {
                    temp /= 10;
                    ++digits;
                }
                return digits + 1; // +1 for negative sign
            }

            num = -num;
        }
    }

    // Optimized binary search for 32-bit integers
    if constexpr (sizeof(T) <= 4)
    {
        std::uint32_t value = static_cast<std::uint32_t>(num);
        std::size_t digits;

        // First level division: < 10^4 or >= 10^4
        if (value < 10000)
        {
            // Second level division: < 10^2 or >= 10^2
            if (value < 100)
            {
                digits = (value < 10) ? 1 : 2;
            }
            else
            {
                digits = (value < 1000) ? 3 : 4;
            }
        }
        else
        {
            // Second level division: < 10^6 or >= 10^6
            if (value < 1000000)
            {
                digits = (value < 100000) ? 5 : 6;
            }
            else
            {
                // Third level division for larger numbers
                if (value < 100000000)
                {
                    digits = (value < 10000000) ? 7 : 8;
                }
                else
                {
                    digits = (value < 1000000000) ? 9 : 10;
                }
            }
        }

        return is_negative ? digits + 1 : digits;
    }
    // Optimized binary search for 64-bit integers
    else if constexpr (sizeof(T) <= 8)
    {
        std::uint64_t value = static_cast<std::uint64_t>(num);
        std::size_t digits;

        // First level division: < 10^10 or >= 10^10
        if (value < 10000000000ULL)
        {
            // Second level division: < 10^5 or >= 10^5
            if (value < 100000)
            {
                // Third level for smaller numbers
                if (value < 100)
                {
                    digits = (value < 10) ? 1 : 2;
                }
                else
                {
                    digits = (value < 1000) ? 3 : (value < 10000) ? 4
                                                                  : 5;
                }
            }
            else
            {
                // Third level for medium numbers
                if (value < 10000000)
                {
                    digits = (value < 1000000) ? 6 : 7;
                }
                else
                {
                    digits = (value < 100000000) ? 8 : (value < 1000000000) ? 9
                                                                            : 10;
                }
            }
        }
        else
        {
            // Second level division: < 10^15 or >= 10^15
            if (value < 1000000000000000ULL)
            {
                // Third level for larger numbers
                if (value < 10000000000000ULL)
                {
                    digits = (value < 100000000000ULL) ? 11 : (value < 1000000000000ULL) ? 12
                                                                                         : 13;
                }
                else
                {
                    digits = (value < 100000000000000ULL) ? 14 : 15;
                }
            }
            else
            {
                // Third level for very large numbers
                if (value < 100000000000000000ULL)
                {
                    digits = (value < 10000000000000000ULL) ? 16 : 17;
                }
                else
                {
                    digits = (value < 1000000000000000000ULL) ? 18 : (value < 10000000000000000000ULL) ? 19
                                                                                                       : 20;
                }
            }
        }

        return is_negative ? digits + 1 : digits;
    }
    // For larger integer types, use more precise calculation
    else
    {
        // Use iterative division instead of log10 for better precision
        std::size_t digits = 0;
        T temp = num;
        while (temp > 0)
        {
            temp /= 10;
            ++digits;
        }
        return is_negative ? digits + 1 : digits;
    }
}

inline void runtime::Atoi(bool& b, const char* str, const std::size_t len) noexcept
{
    if (!str || len == 0)
    {
        b = false; // Validate inputs in all builds
        return;
    }

    // Interpret common boolean string forms case-insensitively within [str, str+len)
    auto iequal = [](char a, char c)
    { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(c)); };
    auto equals_ci = [&](const char* lit)
    {
        const std::size_t m = std::strlen(lit);
        if (m != len)
            return false;
        for (std::size_t i = 0; i < m; ++i)
            if (!iequal(str[i], lit[i]))
                return false;
        return true;
    };

    if (len == 1 && (str[0] == '1' || str[0] == '0'))
    {
        b = (str[0] == '1');
        return;
    }

    if (equals_ci("true") || equals_ci("yes") || equals_ci("on"))
    {
        b = true;
        return;
    }
    if (equals_ci("false") || equals_ci("no") || equals_ci("off"))
    {
        b = false;
        return;
    }

    // Fallback: any non-empty, non-"0" treated as true to preserve backward behavior minimally
    b = !(len == 1 && str[0] == '0');
}