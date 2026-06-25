// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <gtest/gtest.h>

#include "inferloop/server/engine/kv_block_pool.h"

namespace
{
    CKvBlockPoolConfig MakeConfig(const std::uint32_t totalBlocks = 5U) noexcept
    {
        CKvBlockPoolConfig cfg;
        cfg.blockSize = 4U;
        cfg.totalBlocks = totalBlocks;
        cfg.numLayers = 2U;
        cfg.numKvHeads = 3U;
        cfg.headDim = 5U;
        cfg.elemBytes = 2U;
        return cfg;
    }
}

TEST(KvBlockPoolTest, InitRejectsInvalidConfigs)
{
    CKvBlockPool pool;

    CKvBlockPoolConfig cfg = MakeConfig();
    cfg.totalBlocks = 0U;
    EXPECT_FALSE(pool.Init(cfg));

    cfg = MakeConfig();
    cfg.blockSize = 0U;
    EXPECT_FALSE(pool.Init(cfg));

    cfg = MakeConfig();
    cfg.numLayers = 0U;
    EXPECT_FALSE(pool.Init(cfg));

    cfg = MakeConfig();
    cfg.numKvHeads = 0U;
    EXPECT_FALSE(pool.Init(cfg));

    cfg = MakeConfig();
    cfg.headDim = 0U;
    EXPECT_FALSE(pool.Init(cfg));
}

TEST(KvBlockPoolTest, AllocAppendFreeAndCapacityHelpersFollowCurrentImplementation)
{
    CKvBlockPool pool;
    ASSERT_TRUE(pool.Init(MakeConfig()));

    EXPECT_EQ(pool.NumFreeBlocks(), 5U);
    EXPECT_EQ(pool.TotalBlocks(), 5U);
    EXPECT_EQ(pool.BlockSize(), 4U);
    EXPECT_EQ(pool.BytesPerBlock(), 480U);
    EXPECT_EQ(pool.TokenCapacity(), 20U);
    EXPECT_EQ(CKvBlockPool::ComputeTotalBlocks(480U, 4U, 2U, 3U, 5U, 2U), 1U);
    EXPECT_EQ(CKvBlockPool::ComputeTotalBlocks(123U, 0U, 2U, 3U, 5U, 2U), 0U);

    ASSERT_TRUE(pool.AllocSequence(7));
    EXPECT_EQ(pool.NumFreeBlocks(), 4U);
    ASSERT_EQ(pool.BlockTable(7).size(), 1U);
    EXPECT_EQ(pool.BlockTable(7)[0], 0U);
    EXPECT_EQ(pool.GetBlockIds(7).size(), 1U);
    EXPECT_EQ(pool.SeqLen(7), 0U);
    EXPECT_EQ(pool.LastPageLen(7, pool.BlockSize()), 0U);

    EXPECT_TRUE(pool.AllocSequence(7));
    EXPECT_EQ(pool.NumFreeBlocks(), 4U);

    EXPECT_EQ(pool.AppendToken(7, 1U), CKvBlockPool::INVALID_BLOCK);
    EXPECT_EQ(pool.SeqLen(7), 0U);

    EXPECT_EQ(pool.AppendToken(7, 4U), 1U);
    EXPECT_EQ(pool.AppendToken(7, 8U), 2U);
    EXPECT_EQ(pool.SeqLen(7), 2U);
    EXPECT_EQ(pool.LastPageLen(7, pool.BlockSize()), 2U);

    EXPECT_EQ(pool.AppendToken(7, 12U), 3U);
    EXPECT_EQ(pool.AppendToken(7, 16U), 4U);
    EXPECT_EQ(pool.SeqLen(7), 4U);
    EXPECT_EQ(pool.LastPageLen(7, pool.BlockSize()), pool.BlockSize());
    EXPECT_EQ(pool.NumFreeBlocks(), 0U);
    EXPECT_EQ(pool.AppendToken(7, 20U), CKvBlockPool::POOL_FULL);

    pool.FreeSequence(7);
    EXPECT_TRUE(pool.BlockTable(7).empty());
    EXPECT_EQ(pool.SeqLen(7), 0U);
    EXPECT_EQ(pool.NumFreeBlocks(), 5U);
}

TEST(KvBlockPoolTest, UnknownSequenceAndRecycledBlocksUseExpectedSentinels)
{
    CKvBlockPool pool;
    ASSERT_TRUE(pool.Init(MakeConfig(2U)));

    EXPECT_EQ(pool.AppendToken(99, 4U), CKvBlockPool::POOL_FULL);
    pool.FreeSequence(99);

    ASSERT_TRUE(pool.AllocSequence(1));
    ASSERT_TRUE(pool.AllocSequence(2));
    EXPECT_EQ(pool.NumFreeBlocks(), 0U);

    pool.FreeSequence(1);
    EXPECT_EQ(pool.NumFreeBlocks(), 1U);

    ASSERT_TRUE(pool.AllocSequence(3));
    ASSERT_EQ(pool.BlockTable(3).size(), 1U);
    EXPECT_EQ(pool.BlockTable(3)[0], 0U);
    EXPECT_EQ(pool.NumFreeBlocks(), 0U);
}
