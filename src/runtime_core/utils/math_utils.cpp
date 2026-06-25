// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/project_assert.h"
#include "runtime_core/utils/math_utils.h"

/**
 * @brief Returns the smallest power of two greater than or equal to n
 * 
 * @param n Input value (must be ≤ 0x80000000 to avoid overflow)
 * @return Next power of two, or special values:
 *         - n == 0           → returns 1 (minimum valid allocation size)
 *         - n in [1, 0x80000000] → returns smallest 2^k >= n
 *         - n > 0x80000000   → returns 0 (overflow indicator)
 * 
 * @warning In Release mode, overflow silently returns 0. Always check:
 * @code
 *   std::uint32_t result = NextPowerOfTwo(n);
 *   if (RUNTIME_CORE_UNLIKELY(result == 0 && n != 0)) {
 *       // Handle overflow: n is too large (> 0x80000000)
 *       return error_code;
 *   }
 * @endcode
 * 
 * @note Special case: NextPowerOfTwo(0) == 1
 *       This is useful for memory allocation where minimum size is 1 byte
 * @note Debug builds assert on overflow to catch caller bugs
 * 
 * @complexity O(1) - uses bit manipulation (6 operations)
 * 
 * @example
 *   NextPowerOfTwo(0)          → 1
 *   NextPowerOfTwo(5)          → 8
 *   NextPowerOfTwo(16)         → 16
 *   NextPowerOfTwo(0x80000000) → 0x80000000
 *   NextPowerOfTwo(0x80000001) → 0 (overflow)
 */
std::uint32_t runtime::NextPowerOfTwo(std::uint32_t n) noexcept
{
    // Add debug-mode overflow check
#if !defined(NDEBUG)
    if (n > 0x80000000u)
    {
        RUNTIME_CORE_ASSERT(false && "NextPowerOfTwo: input exceeds maximum (0x80000000)");
    }
#endif

    if (n == 0)
        return 1;

    --n;          // Decrement to handle exact powers of 2
    n |= n >> 1;  // Propagate highest set bit rightward
    n |= n >> 2;
    n |= n >> 4;
    n |= n >> 8;
    n |= n >> 16;

    return n + 1; // Add 1 to get next power of 2 (wraps to 0 on overflow)
}

/**
 * @brief Computes log2(n) for power-of-two inputs
 * 
 * @param n Must be a power of two (1, 2, 4, 8, 16, ...)
 * @return log2(n) - the exponent k where n == 2^k
 * 
 * @pre n must be a power of two (checked by assertion in debug builds)
 * 
 * @note Uses compiler intrinsics (__builtin_ctz) for GCC/Clang (O(1))
 * @note Falls back to bit-shift loop for other compilers (O(log n))
 * 
 * @complexity O(1) for GCC/Clang (single CPU instruction), O(log n) for others
 * 
 * @example
 *   Log2OfPowerOfTwo(1)    → 0  (2^0 = 1)
 *   Log2OfPowerOfTwo(8)    → 3  (2^3 = 8)
 *   Log2OfPowerOfTwo(1024) → 10 (2^10 = 1024)
 */
std::uint32_t runtime::Log2OfPowerOfTwo(std::uint32_t n) noexcept
{
    // Ensure n is a power of two
    RUNTIME_CORE_ASSERT(isPowerOfTwo(n));

#if defined(__GNUC__) || defined(__clang__)
    // Use GCC/Clang builtin to count trailing zeros (index of lowest set bit)
    // This is a single CPU instruction (BSF/TZCNT) on x86, O(1) complexity
    return static_cast<std::uint32_t>(__builtin_ctz(n));
#else
    // Fallback: iterative right-shift, O(log n) complexity
    std::uint32_t power = 0;
    while (n > 1)
    {
        n >>= 1;  // Right-shift by 1 (equivalent to dividing by 2)
        power++;
    }
    return power;
#endif
}