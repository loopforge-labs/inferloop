// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <string>
#include <type_traits>

#include <fmt/format.h>
#include <gtest/gtest.h>

#include "runtime_core/container/runtime_string.h"
#include "runtime_core/container/runtime_string_view.h"

namespace
{
    using runtime::RuntimeString;
    using runtime::RuntimeStringView;
}

TEST(RuntimeStringViewTest, DefaultViewProvidesSafeEmptySemantics)
{
    const RuntimeStringView view;

    EXPECT_EQ(view.data(), nullptr);
    EXPECT_EQ(view.Data(), nullptr);
    EXPECT_EQ(view.getBuffer(), nullptr);
    ASSERT_NE(view.c_str(), nullptr);
    EXPECT_STREQ(view.c_str(), "");
    EXPECT_EQ(view.Size(), 0U);
    EXPECT_EQ(view.getSize(), 0U);
    EXPECT_TRUE(view.isEmpty());
    EXPECT_TRUE(view.empty());
    EXPECT_EQ(view.Back(), '\0');
    EXPECT_EQ(view.At(0U), '\0');
    EXPECT_TRUE(view == "");
    EXPECT_TRUE(view == nullptr);
}

TEST(RuntimeStringViewTest, ConstructorsAssignAndClearKeepAliasApisConsistent)
{
    const char raw[] = "sample";
    const RuntimeStringView sized(raw, 3U);
    EXPECT_EQ(sized.Size(), 3U);
    EXPECT_EQ(sized[0], 's');
    EXPECT_EQ(sized.At(2U), 'm');
    EXPECT_EQ(sized.At(3U), '\0');
    EXPECT_EQ(sized.Back(), 'm');

    const RuntimeStringView nullTerminated(raw);
    EXPECT_EQ(nullTerminated.Size(), 6U);
    EXPECT_EQ(nullTerminated.Back(), 'e');

    RuntimeStringView mutableView;
    mutableView.Assign(raw + 1, 4U);
    EXPECT_EQ(mutableView.size(), 4U);
    EXPECT_EQ(mutableView.data(), raw + 1);
    EXPECT_EQ(mutableView.Back(), 'l');

    mutableView.assign(nullptr, 5U);
    EXPECT_TRUE(mutableView.empty());
    EXPECT_EQ(mutableView.data(), nullptr);
    EXPECT_STREQ(mutableView.c_str(), "");

    mutableView.assign(raw + 2, 2U);
    mutableView.clear();
    EXPECT_TRUE(mutableView.isEmpty());
    EXPECT_EQ(mutableView.getBuffer(), nullptr);

    mutableView.Assign(raw, 1U);
    mutableView.Clear();
    EXPECT_TRUE(mutableView.isEmpty());
    EXPECT_EQ(mutableView.Back(), '\0');
}

TEST(RuntimeStringViewTest, EqualityOperatorsCompareLengthAndContentSafely)
{
    const char first[] = "alpha";
    const char second[] = {'a', 'l', 'p', 'h', 'a', '\0'};
    const char shorter[] = "alph";
    const char longer[] = "alphabet";

    const RuntimeStringView lhs(first, 5U);
    const RuntimeStringView same(second, 5U);
    const RuntimeStringView different(first, 4U);
    const RuntimeStringView empty(nullptr, 0U);

    EXPECT_TRUE(lhs == same);
    EXPECT_FALSE(lhs != same);
    EXPECT_FALSE(lhs == different);
    EXPECT_TRUE(lhs != different);
    EXPECT_TRUE(lhs == "alpha");
    EXPECT_FALSE(lhs == shorter);
    EXPECT_FALSE(lhs == longer);
    EXPECT_TRUE(lhs != nullptr);
    EXPECT_TRUE(empty == "");
    EXPECT_TRUE(empty == nullptr);
    EXPECT_FALSE(empty != "");
}

TEST(RuntimeStringViewTest, WorksWithRuntimeStringAndFmtFormatter)
{
    const char raw[] = {'A', '\0', 'B', 'C'};
    const RuntimeStringView view(raw, sizeof(raw));
    const RuntimeString owned(view);

    EXPECT_EQ(std::string(owned.data(), owned.Size()), std::string(raw, sizeof(raw)));

    const std::string formatted = fmt::format("{}", view);
    const std::string expected(raw, sizeof(raw));
    EXPECT_EQ(formatted, expected);
}

TEST(RuntimeStringViewTest, TypeTraitsReflectCheapNonOwningValueSemantics)
{
    using View = RuntimeStringView;

    static_assert(std::is_copy_constructible_v<View>);
    static_assert(std::is_move_constructible_v<View>);
    static_assert(!std::is_copy_assignable_v<View>);
    static_assert(!std::is_move_assignable_v<View>);
    static_assert(std::is_standard_layout_v<View>);

    static_assert(noexcept(View{}));
    static_assert(noexcept(View(static_cast<const char*>(nullptr), 0U)));
    static_assert(noexcept(View("x")));
    static_assert(noexcept(std::declval<View&>().Assign(static_cast<const char*>(nullptr), 0U)));
    static_assert(noexcept(std::declval<View&>().assign(static_cast<const char*>(nullptr), 0U)));
    static_assert(noexcept(std::declval<const View&>().c_str()));
    static_assert(noexcept(std::declval<const View&>().data()));
    static_assert(noexcept(std::declval<const View&>().Data()));
    static_assert(noexcept(std::declval<const View&>().getBuffer()));
    static_assert(noexcept(std::declval<const View&>().Size()));
    static_assert(noexcept(std::declval<const View&>().getSize()));
    static_assert(noexcept(std::declval<const View&>().size()));
    static_assert(noexcept(std::declval<const View&>().isEmpty()));
    static_assert(noexcept(std::declval<const View&>().empty()));
    static_assert(noexcept(std::declval<const View&>().Back()));
    static_assert(noexcept(std::declval<const View&>().At(0U)));
    static_assert(noexcept(std::declval<const View&>() == std::declval<const View&>()));
    static_assert(noexcept(std::declval<const View&>() != std::declval<const View&>()));
    static_assert(noexcept(std::declval<const View&>() == static_cast<const char*>(nullptr)));
    static_assert(noexcept(std::declval<const View&>() != static_cast<const char*>(nullptr)));
}
