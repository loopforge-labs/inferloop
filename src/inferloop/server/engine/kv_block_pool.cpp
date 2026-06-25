// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "kv_block_pool.h"

#include <numeric>

// ─────────────────────────────────────────────────────────────────────────────
// Static helper
// ─────────────────────────────────────────────────────────────────────────────

uint32_t CKvBlockPool::ComputeTotalBlocks(
    uint64_t deviceBytes,
    uint32_t blockSize,
    uint32_t numLayers,
    uint32_t numKvHeads,
    uint32_t headDim,
    uint32_t elemBytes) noexcept
{
    if (blockSize == 0 || numLayers == 0 || numKvHeads == 0 || headDim == 0 || elemBytes == 0)
        return 0;
    const uint64_t bpb =
        static_cast<uint64_t>(2u) *
        static_cast<uint64_t>(numLayers) *
        static_cast<uint64_t>(numKvHeads) *
        static_cast<uint64_t>(blockSize) *
        static_cast<uint64_t>(headDim) *
        static_cast<uint64_t>(elemBytes);
    if (bpb == 0) return 0;
    return static_cast<uint32_t>(deviceBytes / bpb);
}

// ─────────────────────────────────────────────────────────────────────────────
// Init
// ─────────────────────────────────────────────────────────────────────────────

bool CKvBlockPool::Init(const CKvBlockPoolConfig& cfg) noexcept
{
    if (cfg.totalBlocks == 0 || cfg.blockSize == 0) return false;
    if (cfg.numLayers == 0 || cfg.numKvHeads == 0 || cfg.headDim == 0) return false;

    m_blockSize   = cfg.blockSize;
    m_totalBlocks = cfg.totalBlocks;
    m_bytesPerBlock =
        static_cast<uint64_t>(2u) *
        static_cast<uint64_t>(cfg.numLayers) *
        static_cast<uint64_t>(cfg.numKvHeads) *
        static_cast<uint64_t>(cfg.blockSize) *
        static_cast<uint64_t>(cfg.headDim) *
        static_cast<uint64_t>(cfg.elemBytes);

    m_free.resize(cfg.totalBlocks);
    // Free list: block 0 on top (popped first).
    std::iota(m_free.rbegin(), m_free.rend(), 0u);
    m_seqBlocks.clear();
    m_seqTokens.clear();
    return true;
}

// ─────────────────────────────────────────────────────────────────────────────
// AllocSequence
// ─────────────────────────────────────────────────────────────────────────────

bool CKvBlockPool::AllocSequence(int32_t seqId) noexcept
{
    if (m_seqBlocks.count(seqId)) return true;  // already allocated — idempotent
    if (m_free.empty()) return false;
    auto& blocks = m_seqBlocks[seqId];
    blocks.push_back(m_free.back());
    m_free.pop_back();
    m_seqTokens[seqId] = 0u;
    return true;
}

// ─────────────────────────────────────────────────────────────────────────────
// AppendToken
// ─────────────────────────────────────────────────────────────────────────────

int32_t CKvBlockPool::AppendToken(int32_t seqId, uint32_t totalTokens) noexcept
{
    if (!m_seqBlocks.count(seqId))
        return POOL_FULL;  // unknown sequence — caller must AllocSequence first

    if (m_blockSize == 0 || totalTokens == 0) return INVALID_BLOCK;

    // A new block is needed when totalTokens is an exact multiple of blockSize
    // (i.e. the sequence has filled the current block completely).
    if (totalTokens % m_blockSize != 0u) return INVALID_BLOCK;

    if (m_free.empty()) return POOL_FULL;

    const uint32_t blockId = m_free.back();
    m_free.pop_back();
    m_seqBlocks[seqId].push_back(blockId);
    m_seqTokens[seqId]++;
    return static_cast<int32_t>(blockId);
}

// ─────────────────────────────────────────────────────────────────────────────
// FreeSequence
// ─────────────────────────────────────────────────────────────────────────────

void CKvBlockPool::FreeSequence(int32_t seqId) noexcept
{
    auto it = m_seqBlocks.find(seqId);
    if (it == m_seqBlocks.end()) return;
    for (uint32_t blk : it->second)
        m_free.push_back(blk);
    m_seqBlocks.erase(it);
    m_seqTokens.erase(seqId);
}

// ─────────────────────────────────────────────────────────────────────────────
// GetBlockIds / BlockTable
// ─────────────────────────────────────────────────────────────────────────────

static const std::vector<uint32_t> kEmptyBlocks;

const std::vector<uint32_t>& CKvBlockPool::GetBlockIds(int32_t seqId) const noexcept
{
    auto it = m_seqBlocks.find(seqId);
    return (it != m_seqBlocks.end()) ? it->second : kEmptyBlocks;
}

const std::vector<uint32_t>& CKvBlockPool::BlockTable(int32_t seqId) const noexcept
{
    return GetBlockIds(seqId);
}

// ─────────────────────────────────────────────────────────────────────────────
// SeqLen / LastPageLen
// ─────────────────────────────────────────────────────────────────────────────

uint32_t CKvBlockPool::SeqLen(int32_t seqId) const noexcept
{
    auto it = m_seqTokens.find(seqId);
    return (it != m_seqTokens.end()) ? it->second : 0u;
}

uint32_t CKvBlockPool::LastPageLen(int32_t seqId, uint32_t blockSize) const noexcept
{
    const uint32_t sl = SeqLen(seqId);
    if (sl == 0) return 0u;
    const uint32_t rem = sl % blockSize;
    return (rem == 0u) ? blockSize : rem;
}
