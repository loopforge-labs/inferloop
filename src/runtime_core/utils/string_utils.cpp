// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/container/runtime_string.h"
#include "runtime_core/utils/string_utils.h"

// Invariants:
// - Zero-length ranges are considered equal regardless of pointer values
// - Non-empty ranges require non-null pointers
// - Fast path when the two pointers are identical
bool runtime::isStringEqual(const char* psz1, const std::size_t n1, const char* psz2, const std::size_t n2) noexcept
{
    if (n1 != n2)
    {
        return false;
    }
    // Both zero-length: equal regardless of pointer values
    if (n1 == 0)
    {
        return true;
    }
    // Non-empty ranges require non-null pointers
    if (!psz1 || !psz2)
    {
        return false;
    }
    // Fast path: same buffer and length
    if (psz1 == psz2)
    {
        return true;
    }
    return std::memcmp(psz1, psz2, n1) == 0;
}

// void runtime::Atoi(float& f, const char* str, const std::uint32_t len)
//{
//    const RuntimeString temp(str, len);
//
//    f = std::strtof(temp.c_str(), nullptr);
// }
//
// void runtime::Atoi(double& d, const char* str, const std::uint32_t len)
//{
//    const RuntimeString temp(str, len);
//
//    d = std::strtod(temp.c_str(), nullptr);
// }