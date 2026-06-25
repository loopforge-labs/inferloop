// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

// =============================================================================
// CKvBlockPool — paged KV-cache block allocator (vLLM-style block management).
//
// The pool manages a fixed number of physical blocks.  Each sequence is
// assigned a list of physical blocks as it grows.  All metadata is host-side;
// the device slab is owned by CIflInferEngine.
// =============================================================================

struct CKvBlockPoolConfig
{
    uint32_t blockSize{64};    // tokens per block
    uint32_t totalBlocks{0};   // total physical block count
    uint32_t numLayers{0};
    uint32_t numKvHeads{0};
    uint32_t headDim{0};
    uint32_t elemBytes{2};     // fp16 = 2
};

class CKvBlockPool
{
public:
    static constexpr int32_t INVALID_BLOCK = -1;  // no new block allocated
    static constexpr int32_t POOL_FULL     = -2;  // pool exhausted

    // Static helper: how many blocks fit in `deviceBytes` bytes.
    [[nodiscard]] static uint32_t ComputeTotalBlocks(
        uint64_t deviceBytes,
        uint32_t blockSize,
        uint32_t numLayers,
        uint32_t numKvHeads,
        uint32_t headDim,
        uint32_t elemBytes) noexcept;

    bool Init(const CKvBlockPoolConfig& cfg) noexcept;

    // Allocate one initial block for `seqId`.
    // Returns true on success; also returns true if seqId already allocated
    // (idempotent — no double-alloc).
    [[nodiscard]] bool AllocSequence(int32_t seqId) noexcept;

    // Record that token at absolute position `totalTokens` (1-based) is being
    // stored for `seqId`.  When totalTokens crosses a block boundary (i.e.
    // (totalTokens - 1) % blockSize == 0), a new physical block is allocated.
    //
    // Returns:
    //   INVALID_BLOCK  – position is inside an already-allocated block; no new block needed.
    //   POOL_FULL      – a new block is needed but the pool is exhausted.
    //   >= 0           – the newly allocated physical block ID.
    [[nodiscard]] int32_t AppendToken(int32_t seqId, uint32_t totalTokens) noexcept;

    // Release all blocks held by `seqId`.
    void FreeSequence(int32_t seqId) noexcept;

    // Physical block IDs assigned to `seqId` (in allocation order).
    [[nodiscard]] const std::vector<uint32_t>& GetBlockIds(int32_t seqId) const noexcept;
    [[nodiscard]] const std::vector<uint32_t>& BlockTable(int32_t seqId) const noexcept;

    // Number of NEW blocks allocated via AppendToken (does NOT count the initial
    // block from AllocSequence).
    [[nodiscard]] uint32_t SeqLen(int32_t seqId) const noexcept;

    // How many tokens are logically placed in the last block.
    // Returns blockSize when the last block is exactly full (SeqLen % blockSize == 0
    // and SeqLen > 0).
    [[nodiscard]] uint32_t LastPageLen(int32_t seqId, uint32_t blockSize) const noexcept;

    [[nodiscard]] uint32_t FreeBlocks()    const noexcept { return static_cast<uint32_t>(m_free.size()); }
    [[nodiscard]] uint32_t NumFreeBlocks() const noexcept { return FreeBlocks(); }
    [[nodiscard]] uint32_t TotalBlocks()   const noexcept { return m_totalBlocks; }
    [[nodiscard]] uint32_t TokenCapacity() const noexcept { return m_totalBlocks * m_blockSize; }
    [[nodiscard]] uint32_t BlockSize()     const noexcept { return m_blockSize; }

    // bytes per physical block = 2×numLayers×numKvHeads×blockSize×headDim×elemBytes
    [[nodiscard]] uint64_t BytesPerBlock() const noexcept { return m_bytesPerBlock; }

private:
    uint32_t m_blockSize{64};
    uint32_t m_totalBlocks{0};
    uint64_t m_bytesPerBlock{0};

    std::vector<uint32_t>                              m_free;
    std::unordered_map<int32_t, std::vector<uint32_t>> m_seqBlocks;  // physical block list
    std::unordered_map<int32_t, uint32_t>              m_seqTokens;  // AppendToken call count
};
