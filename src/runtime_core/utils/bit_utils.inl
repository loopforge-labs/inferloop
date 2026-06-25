// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// Decay type: remove cv and references
template <typename T>
using runtime_decay_t = std::remove_cv_t<std::remove_reference_t<T>>;

// Select underlying type only for enums to avoid instantiating underlying_type for non-enums
template <typename T, bool isEnum>
struct runtime_underlying_helper
{
    using type = runtime_decay_t<T>;
};

template <typename T>
struct runtime_underlying_helper<T, true>
{
    using type = typename std::underlying_type<runtime_decay_t<T>>::type;
};

template <typename T>
using runtime_under_t = typename runtime_underlying_helper<T, std::is_enum<runtime_decay_t<T>>::value>::type;

template <typename WordType>
using runtime_uword_t = std::make_unsigned_t<runtime_under_t<WordType>>;

template <typename BitsType>
using runtime_ubits_t = std::make_unsigned_t<runtime_under_t<BitsType>>;

template <typename WordType, typename BitType>
constexpr bool runtime::isBitEnabled(WordType word, BitType mask) noexcept
{
    static_assert(std::is_integral_v<runtime_under_t<WordType>> || std::is_enum_v<WordType>, "WordType must be integral or enum");
    static_assert(std::is_integral_v<runtime_under_t<BitType>> || std::is_enum_v<BitType>, "BitType must be integral or enum");

    const runtime_uword_t<WordType> w = static_cast<runtime_uword_t<WordType>>(static_cast<runtime_under_t<WordType>>(word));
    const runtime_uword_t<WordType> m = static_cast<runtime_uword_t<WordType>>(static_cast<runtime_ubits_t<BitType>>(mask));
    return (w & m) != 0;
}

template <typename WordType, typename BitType>
constexpr bool runtime::isBitDisabled(WordType word, BitType mask) noexcept
{
    return !isBitEnabled(word, mask);
}

template <typename WordType, typename BitsType>
constexpr void runtime::setBits(WordType& word, BitsType bits) noexcept
{
    static_assert(std::is_integral_v<runtime_under_t<WordType>> || std::is_enum_v<WordType>, "WordType must be integral or enum");
    static_assert(std::is_integral_v<runtime_under_t<BitsType>> || std::is_enum_v<BitsType>, "BitsType must be integral or enum");

    runtime_uword_t<WordType> w = static_cast<runtime_uword_t<WordType>>(static_cast<runtime_under_t<WordType>>(word));
    const runtime_uword_t<WordType> b = static_cast<runtime_uword_t<WordType>>(static_cast<runtime_ubits_t<BitsType>>(bits));
    w |= b;
    word = static_cast<WordType>(static_cast<runtime_under_t<WordType>>(w));
}

template <typename WordType, typename BitsType>
constexpr void runtime::clearBits(WordType& word, BitsType bits) noexcept
{
    static_assert(std::is_integral_v<runtime_under_t<WordType>> || std::is_enum_v<WordType>, "WordType must be integral or enum");
    static_assert(std::is_integral_v<runtime_under_t<BitsType>> || std::is_enum_v<BitsType>, "BitsType must be integral or enum");

    runtime_uword_t<WordType> w = static_cast<runtime_uword_t<WordType>>(static_cast<runtime_under_t<WordType>>(word));
    const runtime_uword_t<WordType> b = static_cast<runtime_uword_t<WordType>>(static_cast<runtime_ubits_t<BitsType>>(bits));
    w &= ~b;
    word = static_cast<WordType>(static_cast<runtime_under_t<WordType>>(w));
}
