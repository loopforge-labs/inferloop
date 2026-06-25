// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

namespace runtime
{
    // Returns true if any bit in 'mask' is set in 'word'. Supports integral or enum/enum class types.
    template <typename WordType, typename BitType>
    [[nodiscard]] constexpr bool isBitEnabled(WordType word, BitType mask) noexcept;

    // Returns true if none of bits in 'mask' is set in 'word'.
    template <typename WordType, typename BitType>
    [[nodiscard]] constexpr bool isBitDisabled(WordType word, BitType mask) noexcept;

    // Sets bits present in 'bits' mask.
    template <typename WordType, typename BitsType>
    constexpr void setBits(WordType& word, BitsType bits) noexcept;

    // Clears bits present in 'bits' mask.
    template <typename WordType, typename BitsType>
    constexpr void clearBits(WordType& word, BitsType bits) noexcept;
} // namespace runtime

#include "runtime_core/utils/bit_utils.inl"
