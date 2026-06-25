// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "ifl_llm_backend.h"
#include "engine/kv_block_pool.h"
#include "engine/hw_ops.h"
#include "engine/weight_layout.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// =============================================================================
// CIflInferEngine<HwOps> — Self-developed C++ LLM inference engine.
//
// Component sources (all open-source):
//   KV block manager    InferLoop         Apache-2.0  ✅ kv_block_pool.h
//   Embedding gather    InferLoop         Apache-2.0  ✅ engine/kernels/gather.cuh
//   RMSNorm kernel      TRT-LLM adapted   Apache-2.0  ✅ engine/kernels/rms_norm.cuh
//   RoPE kernel         TRT-LLM adapted   Apache-2.0  ✅ engine/kernels/rope_embedding.cuh
//   SwiGLU kernel       TRT-LLM adapted   Apache-2.0  ✅ engine/kernels/swiglu.cuh
//   GEMM (QKV, FFN)     cuBLAS / CANN BLAS NVIDIA/HW   via HwOps::GemmFp16
//   Paged attention     FlashInfer        Apache-2.0   via HwOps::PrefillPagedAttn
//   Weight loading      llama.cpp         MIT          vcpkg package integration point
//   Greedy sampling     InferLoop         Apache-2.0  ✅ GreedySample()
//
// Hardware dispatch: HwOps policy class (compile-time, zero overhead).
//   CudaOps   → cuBLAS + FlashInfer + custom CUDA kernels
//   AscendOps → CANN BLAS + aclnn Attn + custom CANN kernels
//   DcuOps    → rocBLAS + FlashAttn2-HIP + custom HIP kernels
//
// Stub mode (no hardware):
//   HwOps::DeviceMemInfo returns false → m_hasModel = false → mock timing.
// =============================================================================

// Forward declarations
template <typename HwOps> class CIflInferEngine;
struct CIflEngineImpl;

// =============================================================================
// Model architecture metadata (populated from GGUF header at Init()).
// =============================================================================
struct CIflModelArch
{
    uint32_t numLayers{0};
    uint32_t numQHeads{0};
    uint32_t numKvHeads{0};     // after GQA reduction (may be < numQHeads)
    uint32_t headDim{0};
    uint32_t hiddenDim{0};      // = numQHeads * headDim
    uint32_t ffnDim{0};         // intermediate FFN size (typically 4/3 * hiddenDim * 2 for SwiGLU)
    uint32_t vocabSize{0};
    uint32_t maxSeqLen{0};
    float    rmsNormEps{1e-5f};
    float    ropeTheta{10000.0f};
    bool     isGqa{false};      // grouped-query attention (numKvHeads < numQHeads)
    bool     useSwiGlu{true};   // SwiGLU vs GELU
};

// =============================================================================
// Device-side buffer layout inside CIflEngineImpl.
//
// Slab allocations (cudaMalloc):
//   d_weights   — contiguous weight slab; per-layer pointers in m_weights.layers[]
//   d_kvBlocks  — KV cache slab: [totalBlocks, 2, numKvHeads, blockSize, headDim] fp16
//                 layout identical to FlashInfer paged_kv_t requirements
//   d_act[2]    — activation double-buffer: [maxBatch, hiddenDim] fp16
//                 ping-pong between layer input and attention/FFN output
//   d_qkv       — QKV projection buffer: [maxBatch, (numQHeads+2*numKvHeads)*headDim] fp16
//   d_attn_out  — attention output: [maxBatch, numQHeads*headDim] fp16
//   d_ffn_gate  — FFN gate branch: [maxBatch, ffnDim] fp16
//   d_ffn_up    — FFN up branch:   [maxBatch, ffnDim] fp16
//   d_logitsD   — device logits:   [maxBatch, vocabSize] fp16
//   h_logits    — pinned host logits: [maxBatch, vocabSize] float32  (D→H copy target)
//
// Device metadata arrays (small, always int32):
//   d_token_ids    — [maxBatch] token IDs (current decode token per seq)
//   d_positions    — [maxBatch] absolute position of each token
//   d_q_indptr     — [maxSeqs+1] prefix sums of query lengths (prefill)
//   d_kv_indptr    — [maxSeqs+1] prefix sums of KV block counts
//   d_kv_indices   — [maxTotalBlocks] physical block IDs (per virtual slot)
//   d_kv_last_page_len — [maxSeqs] filled tokens in last KV block
// =============================================================================
struct CIflEngineImpl
{
    // Weight slab
    void*    d_weights{nullptr};
    uint64_t weightBytes{0};

    // KV cache slab (FlashInfer paged layout)
    void*    d_kvBlocks{nullptr};
    uint64_t kvSlabBytes{0};

    // Activation buffers
    void*    d_act0{nullptr};      // [maxBatch × hiddenDim]  fp16  (layer input)
    void*    d_act1{nullptr};      // [maxBatch × hiddenDim]  fp16  (layer output / norm)
    void*    d_qkv{nullptr};       // [(numQHeads+2*numKvHeads) × headDim × maxBatch]  fp16
    void*    d_attn_out{nullptr};  // [numQHeads × headDim × maxBatch]  fp16
    void*    d_ffn_gate{nullptr};  // [ffnDim × maxBatch]  fp16
    void*    d_ffn_up{nullptr};    // [ffnDim × maxBatch]  fp16
    void*    d_logitsD{nullptr};   // [maxBatch × vocabSize]  fp16

    // Pinned host logits (D→H copy target)
    void*    h_logits{nullptr};    // [maxBatch × vocabSize]  float32

    // Device metadata (int32 arrays updated each batch)
    int32_t* d_token_ids{nullptr};       // [maxBatch]
    int32_t* d_positions{nullptr};       // [maxBatch]
    int32_t* d_q_indptr{nullptr};        // [maxBatch+1]  prefill query prefix sums
    int32_t* d_kv_indptr{nullptr};       // [maxBatch+1]  KV block prefix sums
    int32_t* d_kv_indices{nullptr};      // [maxTotalBlocks]
    int32_t* d_kv_last_page_len{nullptr};// [maxBatch]

    // Device memory info (captured at Init)
    uint64_t deviceFreeBytes{0};
    uint64_t deviceTotalBytes{0};

    // FlashInfer wrapper handles (void* to avoid FlashInfer header in this TU)
    void*    prefill_handler{nullptr};
    void*    decode_handler{nullptr};
};

// =============================================================================
// CIflInferEngine<HwOps>
// =============================================================================
template <typename HwOps>
class CIflInferEngine final : public CIflLlmBackendBase<CIflInferEngine<HwOps>>
{
public:
    CIflInferEngine();
    ~CIflInferEngine();

    CIflInferEngine(const CIflInferEngine&) = delete;
    CIflInferEngine& operator=(const CIflInferEngine&) = delete;

    // ---- Cold path: startup / shutdown --------------------------------------

    std::int32_t Init(const CIflLlmBackendConfig& config) noexcept;
    void         Shutdown() noexcept;

    [[nodiscard]] const char*    Name()          const noexcept { return HwOps::kName; }
    [[nodiscard]] uint32_t       TokenCapacity() const noexcept;
    [[nodiscard]] uint32_t       MaxSequences()  const noexcept { return m_maxSequences; }
    [[nodiscard]] int32_t        VocabSize()     const noexcept
        { return static_cast<int32_t>(m_arch.vocabSize); }
    [[nodiscard]] uint64_t       DeviceFreeBytes()  const noexcept;
    [[nodiscard]] uint64_t       DeviceTotalBytes() const noexcept;

    // ---- Hot-path CRTP Impl (inlined, called by scheduler) ------------------

    [[nodiscard]] bool HasModelImpl() const noexcept { return m_hasModel; }
    [[nodiscard]] uint32_t BatchLimitImpl()  const noexcept { return m_batchLimit; }
    [[nodiscard]] uint32_t UBatchLimitImpl() const noexcept { return m_uBatchLimit; }

    [[nodiscard]] bool IsEogTokenImpl(int32_t token) const noexcept
    {
        // In mock mode (no real model loaded) never trigger early EoG, because
        // MakeSyntheticGeneratedToken can collide with the EoG token ID.
        return m_hasModel && m_eogTokenId >= 0 && token == m_eogTokenId;
    }

    [[nodiscard]] bool HasSampledTokensImpl() const noexcept
    {
        return !m_sampledTokens.empty();
    }

    [[nodiscard]] int32_t GetSampledTokenImpl(int32_t index) const noexcept
    {
        if (index < 0 || static_cast<size_t>(index) >= m_sampledTokens.size())
            return -1;
        return m_sampledTokens[static_cast<size_t>(index)];
    }

    [[nodiscard]] const float* GetLogitsImpl(int32_t index) const noexcept;

    // Heavy hot-path methods — implemented in ifl_cuda_engine.cpp.
    std::int32_t RunBatchImpl(EIflLlmBatchKind kind,
                               const CIflLlmBatchToken* tokens,
                               std::int32_t tokenCount) noexcept;

    void RemoveSequenceImpl(int32_t seqId) noexcept;

private:
    // ---- Startup helpers (cold path) ----------------------------------------
    bool LoadGgufWeights(const std::string& path) noexcept;
    bool AllocActivationBuffers() noexcept;
    bool AllocKvSlab() noexcept;
    bool AllocMetadataArrays() noexcept;
    bool InitGemmAndAttnHandles() noexcept;

    // ---- Transformer forward pass -------------------------------------------
    std::int32_t RunPrefill(const CIflLlmBatchToken* tokens,
                             std::int32_t tokenCount) noexcept;
    std::int32_t RunDecode(const CIflLlmBatchToken* tokens,
                            std::int32_t tokenCount) noexcept;

    // ---- Batch metadata preparation -----------------------------------------
    // Fills device arrays (d_positions, d_kv_indptr, etc.) for FlashInfer.
    // Returns number of unique sequences in this batch.
    int PrepareKvMetadata(const CIflLlmBatchToken* tokens,
                           int tokenCount,
                           bool isPrefill) noexcept;

    // ---- Greedy sampler (plain C++, hardware-independent) -------------------
    void GreedySample(int32_t batchSize) noexcept;

    // ---- State --------------------------------------------------------------
    bool          m_hasModel{false};
    bool          m_hwAvailable{false};
    CIflModelArch m_arch{};
    int32_t       m_deviceId{-1};
    int32_t       m_eogTokenId{-1};
    uint32_t      m_maxSequences{0};
    uint32_t      m_batchLimit{0};
    uint32_t      m_uBatchLimit{0};
    uint32_t      m_kvBlockSize{16};  // tokens per KV block (PagedAttention page size)

    void* m_stream{nullptr};      // HwOps::CreateStream()
    void* m_gemmHandle{nullptr};  // HwOps::CreateGemmHandle()

    CKvBlockPool     m_kvPool;
    CIflModelWeights m_weights;   // device-pointer table (populated in LoadGgufWeights)

    std::vector<int32_t> m_sampledTokens;
    std::vector<float>   m_logitsBuf;   // host-side [batchSize × vocabSize] float32

    // Host-side KV metadata mirrors (filled per-batch, then H→D copied)
    std::vector<int32_t> m_h_kv_indptr;
    std::vector<int32_t> m_h_kv_indices;
    std::vector<int32_t> m_h_kv_last_page_len;
    std::vector<int32_t> m_h_q_indptr;

    std::unique_ptr<CIflEngineImpl> m_impl;
};

// ---------------------------------------------------------------------------
// Convenience aliases — used by ifl_active_backend.h
// ---------------------------------------------------------------------------
using CIflCudaInferEngine   = CIflInferEngine<CudaOps>;
using CIflAscendInferEngine = CIflInferEngine<AscendOps>;
using CIflDcuInferEngine    = CIflInferEngine<DcuOps>;
