// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <algorithm>
#include <map>
#include <set>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <gtest/gtest.h>

#include "runtime_core/comm_def.h"
#include "runtime_core/type_id_pair.h"

namespace
{
    using runtime::TypeIdPair;
}

TEST(TypeIdPairTest, ConstructorsAccessorsAndStoredFieldsMatch)
{
    const TypeIdPair defaultPair;
    EXPECT_EQ(defaultPair.getType(), runtime::kInvalidType);
    EXPECT_EQ(defaultPair.getID(), runtime::kInvalidId);
    EXPECT_EQ(defaultPair.m_type, runtime::kInvalidType);
    EXPECT_EQ(defaultPair.m_id, runtime::kInvalidId);

    const TypeIdPair explicitPair(12U, 345U);
    EXPECT_EQ(explicitPair.getType(), 12U);
    EXPECT_EQ(explicitPair.getID(), 345U);
    EXPECT_EQ(explicitPair.m_type, 12U);
    EXPECT_EQ(explicitPair.m_id, 345U);
}

TEST(TypeIdPairTest, ComparisonOperatorsUseLexicographicTypeThenIdOrdering)
{
    const TypeIdPair lhs(10U, 20U);
    const TypeIdPair same(10U, 20U);
    const TypeIdPair greaterId(10U, 21U);
    const TypeIdPair greaterType(11U, 0U);

    EXPECT_TRUE(lhs == same);
    EXPECT_FALSE(lhs != same);
    EXPECT_TRUE(lhs != greaterId);
    EXPECT_TRUE(lhs < greaterId);
    EXPECT_TRUE(lhs < greaterType);
    EXPECT_FALSE(greaterType < lhs);
}

TEST(TypeIdPairTest, OrderedContainersUseStableKeyOrdering)
{
    const std::map<TypeIdPair, int> orderedPairs = {
        {TypeIdPair(2U, 9U), 29},
        {TypeIdPair(1U, 8U), 18},
        {TypeIdPair(1U, 7U), 17},
        {TypeIdPair(2U, 1U), 21},
    };

    std::vector<TypeIdPair> orderedKeys;
    orderedKeys.reserve(orderedPairs.size());
    for (const auto& [pair, value] : orderedPairs)
    {
        (void)value;
        orderedKeys.push_back(pair);
    }

    ASSERT_EQ(orderedKeys.size(), 4U);
    EXPECT_EQ(orderedKeys[0], TypeIdPair(1U, 7U));
    EXPECT_EQ(orderedKeys[1], TypeIdPair(1U, 8U));
    EXPECT_EQ(orderedKeys[2], TypeIdPair(2U, 1U));
    EXPECT_EQ(orderedKeys[3], TypeIdPair(2U, 9U));

    const std::set<TypeIdPair> orderedSet = {
        TypeIdPair(3U, 4U),
        TypeIdPair(1U, 9U),
        TypeIdPair(3U, 4U),
        TypeIdPair(1U, 8U),
    };
    ASSERT_EQ(orderedSet.size(), 3U);
    EXPECT_NE(orderedSet.find(TypeIdPair(1U, 8U)), orderedSet.end());
    EXPECT_EQ(orderedSet.find(TypeIdPair(3U, 5U)), orderedSet.end());
}

TEST(TypeIdPairTest, HashCombinesTypeAndIdAndSupportsHashContainers)
{
    const TypeIdPair pair(0x1234U, 0xABCDU);
    const std::size_t expectedHash = static_cast<std::size_t>(0x1234ABCDU);
    EXPECT_EQ(std::hash<TypeIdPair>{}(pair), expectedHash);

    std::unordered_set<TypeIdPair> pairs;
    pairs.insert(pair);
    pairs.insert(TypeIdPair(0x1234U, 0xABCDU));
    pairs.insert(TypeIdPair(0x1234U, 0xABCEU));
    pairs.insert(TypeIdPair(0xABCDU, 0x1234U));

    EXPECT_EQ(pairs.size(), 3U);
    EXPECT_EQ(pairs.count(pair), 1U);
    EXPECT_EQ(pairs.count(TypeIdPair(0x1234U, 0xABCEU)), 1U);
    EXPECT_EQ(pairs.count(TypeIdPair(0xABCDU, 0x1234U)), 1U);

    std::unordered_map<TypeIdPair, int> pairMap;
    pairMap.emplace(TypeIdPair(7U, 8U), 100);
    pairMap[TypeIdPair(7U, 8U)] = 200;
    pairMap.emplace(TypeIdPair(7U, 9U), 300);

    ASSERT_EQ(pairMap.size(), 2U);
    EXPECT_EQ(pairMap.at(TypeIdPair(7U, 8U)), 200);
    EXPECT_EQ(pairMap.at(TypeIdPair(7U, 9U)), 300);
}

TEST(TypeIdPairTest, TypeTraitsConstexprAndSortMatchRuntimeSemantics)
{
    static_assert(std::is_trivially_copyable_v<TypeIdPair>);
    static_assert(std::is_standard_layout_v<TypeIdPair>);
    static_assert(sizeof(TypeIdPair) == sizeof(std::uint32_t));
    static_assert(alignof(TypeIdPair) == alignof(std::uint16_t));
    static_assert(noexcept(TypeIdPair{}));
    static_assert(noexcept(TypeIdPair(1U, 2U)));
    static_assert(noexcept(std::declval<const TypeIdPair&>().getType()));
    static_assert(noexcept(std::declval<const TypeIdPair&>().getID()));
    static_assert(noexcept(std::declval<const TypeIdPair&>() == std::declval<const TypeIdPair&>()));
    static_assert(noexcept(std::declval<const TypeIdPair&>() != std::declval<const TypeIdPair&>()));
    static_assert(noexcept(std::declval<const TypeIdPair&>() < std::declval<const TypeIdPair&>()));
    static_assert(noexcept(std::hash<TypeIdPair>{}(std::declval<const TypeIdPair&>())));

    constexpr TypeIdPair defaultPair;
    constexpr TypeIdPair pair(0xFFFFU, 0x00A5U);
    constexpr TypeIdPair pairCopy = pair;
    static_assert(defaultPair.getType() == runtime::kInvalidType);
    static_assert(defaultPair.getID() == runtime::kInvalidId);
    static_assert(pair.getType() == 0xFFFFU);
    static_assert(pair.getID() == 0x00A5U);
    static_assert(pair == pairCopy);
    static_assert(pair != defaultPair);
    static_assert(defaultPair < pair);
    static_assert(std::hash<TypeIdPair>{}(pair) == static_cast<std::size_t>(0xFFFF00A5U));

    std::vector<TypeIdPair> values = {
        TypeIdPair(9U, 2U),
        TypeIdPair(1U, 5U),
        TypeIdPair(1U, 4U),
        TypeIdPair(8U, 9U),
    };

    std::sort(values.begin(), values.end());

    ASSERT_EQ(values.size(), 4U);
    EXPECT_EQ(values[0], TypeIdPair(1U, 4U));
    EXPECT_EQ(values[1], TypeIdPair(1U, 5U));
    EXPECT_EQ(values[2], TypeIdPair(8U, 9U));
    EXPECT_EQ(values[3], TypeIdPair(9U, 2U));
}
