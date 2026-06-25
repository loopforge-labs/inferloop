// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_string_test_common.h"

namespace
{
    using runtime::RuntimeString;
    using runtime::RuntimeStringView;
    using runtime::test::RuntimeStringTestBase;

    std::string AsBytes(const RuntimeString& value)
    {
        return std::string(value.data(), value.Size());
    }
} // namespace

TEST_F(RuntimeStringTestBase, DefaultNullAndSizedConstructorsKeepExpectedState)
{
    const RuntimeString empty;
    EXPECT_TRUE(empty.isEmpty());
    EXPECT_EQ(empty.Size(), 0U);
    EXPECT_STREQ(empty.c_str(), "");
    EXPECT_FALSE(empty.isUsingHeap());

    const RuntimeString fromNull(nullptr);
    EXPECT_TRUE(fromNull.isEmpty());
    EXPECT_EQ(fromNull.Size(), 0U);
    EXPECT_STREQ(fromNull.c_str(), "");

    const char raw[] = {'A', '\0', 'B', 'C'};
    const RuntimeString sized(raw, sizeof(raw));
    EXPECT_EQ(sized.Size(), sizeof(raw));
    EXPECT_EQ(AsBytes(sized), std::string(raw, sizeof(raw)));
    EXPECT_EQ(sized[0], 'A');
    EXPECT_EQ(sized[1], '\0');
    EXPECT_EQ(sized[2], 'B');
    EXPECT_EQ(sized[3], 'C');
}

TEST_F(RuntimeStringTestBase, ShortAndLongStringsUseExpectedStorage)
{
    const RuntimeString inlineString = MakeInlineString("runtime");
    const RuntimeString heapString = MakeHeapString("runtime");

    ASSERT_GT(InlineCapacity(), 0U);
    EXPECT_FALSE(inlineString.isUsingHeap());
    EXPECT_TRUE(heapString.isUsingHeap());
    EXPECT_LE(inlineString.Size(), InlineCapacity());
    EXPECT_GT(heapString.Size(), InlineCapacity());
}

TEST_F(RuntimeStringTestBase, CopyAndMoveOperationsPreserveValueAndTransferOwnership)
{
    RuntimeString source = MakeHeapString("copy-source");
    const std::string originalBytes = AsBytes(source);

    RuntimeString copied(source);
    ASSERT_EQ(AsBytes(copied), originalBytes);
    copied[0] = 'X';
    EXPECT_NE(copied[0], source[0]);
    EXPECT_EQ(AsBytes(source), originalBytes);

    RuntimeString moved(std::move(source));
    EXPECT_EQ(AsBytes(moved), originalBytes);
    EXPECT_TRUE(source.isEmpty());
    EXPECT_EQ(source.Size(), 0U);
    EXPECT_STREQ(source.c_str(), "");

    RuntimeString target("seed");
    target = std::move(moved);
    EXPECT_EQ(AsBytes(target), originalBytes);
    EXPECT_TRUE(moved.isEmpty());
}

TEST_F(RuntimeStringTestBase, SupportsAssignAppendTrimAndViewInterop)
{
    RuntimeString value("  infer-loop  ");
    value.Trim();
    value.AppendPath("runtime_core");

    EXPECT_STREQ(value.c_str(), "infer-loop/runtime_core");

    const RuntimeStringView suffixView = value.StrView(11);
    const RuntimeString suffix(suffixView);
    EXPECT_STREQ(suffix.c_str(), "runtime_core");
}

TEST_F(RuntimeStringTestBase, SupportsFindOperationsAcrossNormalAndEmbeddedNullContent)
{
    const RuntimeString text("Hello, World!");
    EXPECT_EQ(text.Find('H'), 0U);
    EXPECT_EQ(text.Find('l'), 2U);
    EXPECT_EQ(text.Find('l', 4U), 10U);
    EXPECT_EQ(text.Find('z'), RuntimeString::npos);
    EXPECT_EQ(text.Find("World"), 7U);
    EXPECT_EQ(text.Find(""), 0U);
    EXPECT_EQ(text.Find("missing"), RuntimeString::npos);
    EXPECT_EQ(text.RFind('l'), 10U);
    EXPECT_EQ(text.RFind('o'), 8U);
    EXPECT_EQ(text.RFind('z'), RuntimeString::npos);

    const char raw[] = {'H', 'i', '\0', 'X', '\0'};
    const RuntimeString withNull(raw, sizeof(raw));
    EXPECT_EQ(withNull.Find('\0'), 2U);
    EXPECT_EQ(withNull.RFind('\0'), 4U);
    EXPECT_EQ(AsBytes(withNull), std::string(raw, sizeof(raw)));
}

TEST_F(RuntimeStringTestBase, SupportsPrefixSuffixContainsReplaceInsertAndErase)
{
    RuntimeString value("runtime-core-tests");

    EXPECT_TRUE(value.StartsWith("runtime"));
    EXPECT_TRUE(value.EndsWith("tests"));
    EXPECT_TRUE(value.Contains("core"));

    value.TrimPrefix(RuntimeStringView("runtime-"));
    value.TrimSuffix(RuntimeStringView("-tests"));
    EXPECT_STREQ(value.c_str(), "core");

    value.ReplaceAll("o", "00");
    EXPECT_STREQ(value.c_str(), "c00re");

    value.insert(1U, "++");
    EXPECT_STREQ(value.c_str(), "c++00re");

    value.replace(1U, 2U, "--");
    EXPECT_STREQ(value.c_str(), "c--00re");

    value.erase(1U, 2U);
    EXPECT_STREQ(value.c_str(), "c00re");
}

TEST_F(RuntimeStringTestBase, SupportsCaseTransformResizeClearAndNullAssignments)
{
    RuntimeString value("  MiXeD  ");
    value.TrimLeft();
    value.TrimRight();
    value.MakeLower();
    EXPECT_STREQ(value.c_str(), "mixed");

    value.MakeUpper();
    EXPECT_STREQ(value.c_str(), "MIXED");

    value.resize(8U, 'x');
    EXPECT_EQ(value.Size(), 8U);
    EXPECT_EQ(AsBytes(value), std::string("MIXEDxxx", 8U));

    value.resize(3U);
    EXPECT_STREQ(value.c_str(), "MIX");

    value.Clear();
    EXPECT_TRUE(value.isEmpty());
    EXPECT_STREQ(value.c_str(), "");

    value = "restored";
    value = nullptr;
    EXPECT_TRUE(value.isEmpty());
    EXPECT_STREQ(value.c_str(), "");
}

TEST_F(RuntimeStringTestBase, SupportsBooleanFormatAndStringViewAssignments)
{
    RuntimeString value;
    value = true;
    value += '-';
    value += false;

    EXPECT_STREQ(value.c_str(), "true-false");

    value.Format("{}:{}", "runtime", 7);
    EXPECT_STREQ(value.c_str(), "runtime:7");

    const std::string_view view("view-data");
    value = RuntimeStringView(view.data(), view.size());
    EXPECT_EQ(AsBytes(value), std::string(view));

    const RuntimeString fromStdString(std::string("std-string"));
    EXPECT_STREQ(fromStdString.c_str(), "std-string");

    const RuntimeString partial(std::string_view("Hello, World!"), 7U, 5U);
    EXPECT_STREQ(partial.c_str(), "World");
}
