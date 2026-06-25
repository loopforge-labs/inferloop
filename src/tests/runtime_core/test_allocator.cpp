// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>
#include <cstring>
#include <memory>

#include <gtest/gtest.h>

#include "runtime_core/allocator.h"

namespace
{
    struct AllocatorProbe
    {
        explicit AllocatorProbe(int v) noexcept
            : value(v)
        {
        }

        int value;
    };
}

TEST(AllocatorTest, MallocCallocReallocAndFreeMacrosWork)
{
    void* raw = RUNTIME_CORE_MALLOC(16U);
    ASSERT_NE(raw, nullptr);
    std::memset(raw, 0x5A, 16U);

    raw = RUNTIME_CORE_REALLOC(raw, 32U);
    ASSERT_NE(raw, nullptr);

    void* zeros = RUNTIME_CORE_CALLOC(4U, sizeof(std::uint32_t));
    ASSERT_NE(zeros, nullptr);
    for (std::size_t i = 0; i < 4U; ++i)
    {
        EXPECT_EQ(static_cast<std::uint32_t*>(zeros)[i], 0U);
    }

    RUNTIME_CORE_FREE(raw);
    RUNTIME_CORE_FREE(zeros);
}

TEST(AllocatorTest, SizeAwareAllocationMacrosIgnoreOldSizeButPreserveBehavior)
{
    void* raw = RUNTIME_CORE_SIZE_MALLOC(8U);
    ASSERT_NE(raw, nullptr);
    std::memset(raw, 0x11, 8U);

    raw = RUNTIME_CORE_SIZE_REALLOC(raw, 8U, 24U);
    ASSERT_NE(raw, nullptr);

    RUNTIME_CORE_SIZE_FREE(raw, 24U);
    SUCCEED();
}

TEST(AllocatorTest, NewDeleteAndArrayMacrosConstructObjects)
{
    AllocatorProbe* probe = RUNTIME_CORE_NEW(AllocatorProbe, 42);
    ASSERT_NE(probe, nullptr);
    EXPECT_EQ(probe->value, 42);
    RUNTIME_CORE_DELETE(probe);

    int* array = RUNTIME_CORE_NEW_ARRAY(int, 3U);
    ASSERT_NE(array, nullptr);
    array[0] = 7;
    array[1] = 8;
    array[2] = 9;
    EXPECT_EQ(array[0], 7);
    EXPECT_EQ(array[1], 8);
    EXPECT_EQ(array[2], 9);
    RUNTIME_CORE_DELETE_ARRAY(array);
}

TEST(AllocatorTest, AllocateAndDeallocateAliasesMapToObjectHelpers)
{
    AllocatorProbe* probe = RUNTIME_CORE_ALLOCATE(AllocatorProbe, 77);
    ASSERT_NE(probe, nullptr);
    EXPECT_EQ(probe->value, 77);
    RUNTIME_CORE_DEALLOCATE(probe);

    AllocatorProbe* dynamicProbe = RUNTIME_CORE_DYNAMIC_ALLOCATE(AllocatorProbe, 88);
    ASSERT_NE(dynamicProbe, nullptr);
    EXPECT_EQ(dynamicProbe->value, 88);
    RUNTIME_CORE_DYNAMIC_DEALLOCATE(dynamicProbe);
}
