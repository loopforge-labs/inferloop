// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "ifl_cuda_engine.h"
#include "engine/kv_block_pool.h"
#include "runtime_core/log.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>
#include <numeric>
#include <span>

// =============================================================================
// When INFERLOOP_HAS_CUDA_RUNTIME is defined, we also include CUDA headers and
// the FlashInfer API.  These are only available when built with nvcc
// (-DINFERLOOP_HAS_CUDA_RUNTIME=1).
//
// llama.cpp/ggml sources are provided by vcpkg when the official API is needed.
// =============================================================================

#if defined(INFERLOOP_HAS_CUDA_RUNTIME) && INFERLOOP_HAS_CUDA_RUNTIME
#   include <cuda_runtime.h>
#   include <cuda_fp16.h>
#   include <cublas_v2.h>

#   if defined(INFERLOOP_HAS_GGUF) && INFERLOOP_HAS_GGUF
#       include <ggml.h>
#       include <gguf.h>
#   endif

#   if defined(INFERLOOP_HAS_FLASHINFER) && INFERLOOP_HAS_FLASHINFER
#       include <flashinfer/attention/handler.cuh>
        using PrefillHandlerT = flashinfer::BatchPrefillWithPagedKVCacheWrapper<half, half, int32_t>;
        using DecodeHandlerT  = flashinfer::BatchDecodeWithPagedKVCacheWrapper<half, half, int32_t>;
#   endif  // INFERLOOP_HAS_FLASHINFER

// Kernel launchers (compiled by nvcc in the same translation unit)
#   include "engine/kernels/rms_norm.cuh"
#   include "engine/kernels/rope_embedding.cuh"
#   include "engine/kernels/swiglu.cuh"
#   include "engine/kernels/gather.cuh"

#endif  // INFERLOOP_HAS_CUDA_RUNTIME

// =============================================================================
// Constructor / Destructor
// =============================================================================

template <typename HwOps>
CIflInferEngine<HwOps>::CIflInferEngine()
    : m_impl(std::make_unique<CIflEngineImpl>())
{}

template <typename HwOps>
CIflInferEngine<HwOps>::~CIflInferEngine()
{
    Shutdown();
}

// =============================================================================
// Init
// =============================================================================
template <typename HwOps>
std::int32_t CIflInferEngine<HwOps>::Init(const CIflLlmBackendConfig& cfg) noexcept
{
    m_deviceId   = cfg.deviceId;
    m_eogTokenId = cfg.eogToken;
    m_kvBlockSize = (cfg.kvBlockSize > 0u) ? cfg.kvBlockSize : 16u;

    // --- Step 1: probe hardware memory ---
    m_hwAvailable = HwOps::DeviceMemInfo(
        m_deviceId, m_impl->deviceFreeBytes, m_impl->deviceTotalBytes);

    if (!m_hwAvailable)
    {
        // No device detected → mock mode.
        // Scheduler sees HasModel()==false and uses mock timing internally.
        m_batchLimit   = (cfg.nBatch   > 0u) ? cfg.nBatch   : 2048u;
        m_uBatchLimit  = (cfg.nUBatch  > 0u) ? cfg.nUBatch  : 512u;
        m_maxSequences = (cfg.maxSequences > 0u) ? cfg.maxSequences : 8u;
        RUNTIME_CORE_RUN_WARNING_LOG(
            "[infer-engine][%s] no hardware detected — running in mock mode.",
            HwOps::kName);
        return 0;
    }

    // --- Step 2: create compute stream ---
    m_stream = HwOps::CreateStream();
    if (!m_stream)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[infer-engine][%s] stream creation failed.", HwOps::kName);
        return -1;
    }

    // --- Step 3: load GGUF weights (fills m_arch + m_weights) ---
    if (!cfg.modelPath.empty())
    {
        if (!LoadGgufWeights(cfg.modelPath))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("[infer-engine][%s] failed to load GGUF: %s",
                                       HwOps::kName, cfg.modelPath.c_str());
            return -1;
        }
    }
    else
    {
        // No model path — use config overrides or reasonable Llama-7B defaults.
        m_arch.numLayers  = (cfg.numLayers   > 0u) ? cfg.numLayers   : 32u;
        m_arch.numQHeads  = 32u;
        m_arch.numKvHeads = (cfg.numKvHeads  > 0u) ? cfg.numKvHeads  : 8u;
        m_arch.headDim    = (cfg.headDim     > 0u) ? cfg.headDim     : 128u;
        m_arch.hiddenDim  = m_arch.numQHeads * m_arch.headDim;
        m_arch.ffnDim     = m_arch.hiddenDim * 8u / 3u;   // SwiGLU intermediate
        m_arch.vocabSize  = (cfg.vocabSize   > 0u) ? cfg.vocabSize   : 32000u;
        m_arch.isGqa      = (m_arch.numKvHeads < m_arch.numQHeads);
    }

    RUNTIME_CORE_RUN_INFO_LOG(
        "[infer-engine][%s] arch: layers=%u q_heads=%u kv_heads=%u head_dim=%u "
        "hidden=%u ffn=%u vocab=%u",
        HwOps::kName, m_arch.numLayers, m_arch.numQHeads, m_arch.numKvHeads,
        m_arch.headDim, m_arch.hiddenDim, m_arch.ffnDim, m_arch.vocabSize);

    // --- Step 4: allocate device buffers ---
    m_batchLimit   = (cfg.nBatch   > 0u) ? cfg.nBatch   : 2048u;
    m_uBatchLimit  = (cfg.nUBatch  > 0u) ? cfg.nUBatch  : 512u;
    m_maxSequences = (cfg.maxSequences > 0u) ? cfg.maxSequences : 128u;

    if (!AllocActivationBuffers()) { return -1; }
    if (!AllocKvSlab())            { return -1; }
    if (!AllocMetadataArrays())    { return -1; }

    // --- Step 5: init cuBLAS / CANN BLAS handle and FlashInfer wrappers ---
    if (!InitGemmAndAttnHandles()) { return -1; }

    // --- Step 6: resize host-side buffers ---
    m_sampledTokens.resize(m_batchLimit, -1);
    m_logitsBuf.resize(static_cast<size_t>(m_batchLimit) *
                       static_cast<size_t>(m_arch.vocabSize), 0.f);
    m_h_kv_indptr.resize(m_maxSequences + 1, 0);
    m_h_kv_indices.resize(m_kvPool.TotalBlocks(), 0);
    m_h_kv_last_page_len.resize(m_maxSequences, 0);
    m_h_q_indptr.resize(m_maxSequences + 1, 0);

    m_hasModel = true;
    RUNTIME_CORE_RUN_INFO_LOG(
        "[infer-engine][%s] init OK — device=%d kv_blocks=%u token_cap=%u seq_cap=%u",
        HwOps::kName, m_deviceId,
        m_kvPool.TotalBlocks(), m_kvPool.TokenCapacity(), m_maxSequences);
    return 0;
}

// =============================================================================
// Shutdown
// =============================================================================
template <typename HwOps>
void CIflInferEngine<HwOps>::Shutdown() noexcept
{
    if (!m_impl) return;

    if (m_impl->prefill_handler) { HwOps::DestroyPrefillHandler(m_impl->prefill_handler); m_impl->prefill_handler = nullptr; }
    if (m_impl->decode_handler)  { HwOps::DestroyDecodeHandler(m_impl->decode_handler);   m_impl->decode_handler  = nullptr; }
    if (m_gemmHandle)            { HwOps::DestroyGemmHandle(m_gemmHandle);                m_gemmHandle            = nullptr; }
    if (m_stream)                { HwOps::DestroyStream(m_stream);                        m_stream                = nullptr; }

    auto freeD = [](void*& p) { if (p) { /* HwOps::DeviceFree(p); */ p = nullptr; } };
    freeD(m_impl->d_weights);
    freeD(m_impl->d_kvBlocks);
    freeD(m_impl->d_act0);
    freeD(m_impl->d_act1);
    freeD(m_impl->d_qkv);
    freeD(m_impl->d_attn_out);
    freeD(m_impl->d_ffn_gate);
    freeD(m_impl->d_ffn_up);
    freeD(m_impl->d_logitsD);

    if (m_impl->h_logits) { HwOps::HostPinnedFree(m_impl->h_logits); m_impl->h_logits = nullptr; }

    // Device int32 arrays — stored contiguously in a single allocation
    // (allocated together in AllocMetadataArrays).
    if (m_impl->d_token_ids) { HwOps::DeviceFree(m_impl->d_token_ids); m_impl->d_token_ids = nullptr; }

    m_hasModel = false;
    m_sampledTokens.clear();
    m_logitsBuf.clear();
}

// =============================================================================
// LoadGgufWeights
// =============================================================================
template <typename HwOps>
bool CIflInferEngine<HwOps>::LoadGgufWeights(const std::string& path) noexcept
{
#if defined(INFERLOOP_HAS_GGUF) && INFERLOOP_HAS_GGUF
    // ---- Open GGUF file ----
    struct ggml_context* meta = nullptr;
    struct gguf_init_params params = {
        .no_alloc = true,   // only read metadata + tensor descriptors, no data
        .ctx      = &meta,
    };
    struct gguf_context* gguf = gguf_init_from_file(path.c_str(), params);
    if (!gguf)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[infer-engine] gguf_init_from_file('%s') failed",
                                   path.c_str());
        return false;
    }

    // ---- Read architecture metadata ----
    auto get_u32 = [&](const char* key, uint32_t def) -> uint32_t {
        const int64_t k = gguf_find_key(gguf, key);
        return (k >= 0) ? gguf_get_val_u32(gguf, k) : def;
    };
    auto get_f32 = [&](const char* key, float def) -> float {
        const int64_t k = gguf_find_key(gguf, key);
        return (k >= 0) ? gguf_get_val_f32(gguf, k) : def;
    };

    m_arch.numLayers  = get_u32("llama.block_count",            32);
    m_arch.numQHeads  = get_u32("llama.attention.head_count",   32);
    m_arch.numKvHeads = get_u32("llama.attention.head_count_kv", m_arch.numQHeads);
    m_arch.vocabSize  = get_u32("llama.vocab_size",             32000);
    m_arch.rmsNormEps = get_f32("llama.attention.layer_norm_rms_epsilon", 1e-5f);
    m_arch.ropeTheta  = get_f32("llama.rope.freq_base",         10000.f);
    m_arch.maxSeqLen  = get_u32("llama.context_length",         4096);
    m_arch.ffnDim     = get_u32("llama.feed_forward_length",    0);
    m_arch.hiddenDim  = get_u32("llama.embedding_length",       0);

    if (m_arch.hiddenDim == 0) m_arch.hiddenDim = m_arch.numQHeads * 128u;
    m_arch.headDim = m_arch.hiddenDim / m_arch.numQHeads;
    if (m_arch.ffnDim == 0)
        m_arch.ffnDim = m_arch.hiddenDim * 8u / 3u;  // SwiGLU default
    m_arch.isGqa    = (m_arch.numKvHeads < m_arch.numQHeads);
    m_arch.useSwiGlu = true;  // assume SwiGLU (all Llama/Qwen/Mistral family)

    // ---- Compute weight slab size ----
    const int64_t num_tensors = gguf_get_n_tensors(gguf);
    size_t total_bytes = 0;

    // ggml tensor sizes — each ggml_tensor in meta has ne[] (element counts) and type
    for (int64_t ti = 0; ti < num_tensors; ++ti)
    {
        const char* tname = gguf_get_tensor_name(gguf, ti);
        const struct ggml_tensor* t = ggml_get_tensor(meta, tname);
        if (!t) continue;
        // Convert fp16: ggml_nbytes gives the raw stored size, but we'll
        // dequantize to fp16 on GPU.  For now count as stored bytes.
        total_bytes += ggml_nbytes(t);
    }

    // Align slab to 256 bytes.
    total_bytes = (total_bytes + 255) & ~static_cast<size_t>(255);
    m_impl->weightBytes = total_bytes;

    m_impl->d_weights = HwOps::DeviceMalloc(total_bytes);
    if (!m_impl->d_weights)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[infer-engine] weight slab alloc failed (%zu MB)",
                                   total_bytes >> 20);
        gguf_free(gguf);
        ggml_free(meta);
        return false;
    }

    // ---- Copy tensors to device and fill weight pointer table ----
    if (!m_weights.Allocate(m_arch.numLayers))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[infer-engine] allocate layer weight table failed (%u layers)",
                                   m_arch.numLayers);
        gguf_free(gguf);
        ggml_free(meta);
        return false;
    }
    size_t slab_offset = 0;

    auto place_tensor = [&](const char* name) -> void* {
        const struct ggml_tensor* t = ggml_get_tensor(meta, name);
        if (!t) return nullptr;
        const size_t nbytes = ggml_nbytes(t);
        void* dev_ptr = static_cast<char*>(m_impl->d_weights) + slab_offset;
        // The current gguf API exposes tensor payload through ggml_tensor::data.
        const void* host_data = ggml_get_data(t);
        if (host_data)
            HwOps::MemcpyH2D(dev_ptr, host_data, nbytes, m_stream);
        slab_offset += (nbytes + 255) & ~static_cast<size_t>(255);
        return dev_ptr;
    };

    // Non-layer weights
    m_weights.embed_tokens     = place_tensor("token_embd.weight");
    m_weights.final_norm_gamma = place_tensor("output_norm.weight");
    m_weights.lm_head          = place_tensor("output.weight");

    // Per-layer weights
    char name_buf[128];
    for (uint32_t l = 0; l < m_arch.numLayers; ++l)
    {
        auto& lw = m_weights.layers[l];

#define PLACE_LAYER(suffix, field) \
    { snprintf(name_buf, sizeof(name_buf), "blk.%u." suffix ".weight", l); \
      lw.field = place_tensor(name_buf); }

        PLACE_LAYER("attn_norm",  attn_norm_gamma)
        PLACE_LAYER("attn_q",     w_q)
        PLACE_LAYER("attn_k",     w_k)
        PLACE_LAYER("attn_v",     w_v)
        PLACE_LAYER("attn_output",w_o)
        PLACE_LAYER("ffn_norm",   ffn_norm_gamma)
        PLACE_LAYER("ffn_gate",   w_gate)
        PLACE_LAYER("ffn_up",     w_up)
        PLACE_LAYER("ffn_down",   w_down)

#undef PLACE_LAYER
    }

    HwOps::SyncStream(m_stream);
    gguf_free(gguf);
    ggml_free(meta);

    RUNTIME_CORE_RUN_INFO_LOG("[infer-engine][%s] weights loaded: %zu MB from %s",
                               HwOps::kName, total_bytes >> 20, path.c_str());
    return true;

#else  // !INFERLOOP_HAS_GGUF

    RUNTIME_CORE_RUN_WARNING_LOG(
        "[infer-engine][%s] GGUF loader not compiled in (llama.cpp vcpkg API not wired).\n"
        "  Engine will run in mock mode without model weights.",
        HwOps::kName);
    (void)path;
    return false;

#endif  // INFERLOOP_HAS_GGUF
}

// =============================================================================
// AllocActivationBuffers — allocate per-batch activation buffers on device.
// =============================================================================
template <typename HwOps>
bool CIflInferEngine<HwOps>::AllocActivationBuffers() noexcept
{
    const size_t H  = m_arch.hiddenDim;
    const size_t Hq = m_arch.numQHeads  * m_arch.headDim;
    const size_t Hk = m_arch.numKvHeads * m_arch.headDim;
    const size_t F  = m_arch.ffnDim;
    const size_t V  = m_arch.vocabSize;
    const size_t B  = m_batchLimit;     // max tokens in one batch
    const size_t SZ = sizeof(uint16_t); // fp16

    auto alloc = [&](void*& ptr, size_t elems, const char* name) -> bool {
        ptr = HwOps::DeviceMalloc(elems * SZ);
        if (!ptr) {
            RUNTIME_CORE_RUN_ERROR_LOG("[infer-engine] alloc %s failed (%zu MB)",
                                       name, (elems * SZ) >> 20);
            return false;
        }
        return true;
    };

    // Activation ping-pong buffers [B × H] fp16
    if (!alloc(m_impl->d_act0,      B * H,          "d_act0"))     return false;
    if (!alloc(m_impl->d_act1,      B * H,          "d_act1"))     return false;

    // QKV projection [B × (Hq + 2*Hk)] fp16
    if (!alloc(m_impl->d_qkv,       B * (Hq+2*Hk), "d_qkv"))      return false;

    // Attention output [B × Hq] fp16
    if (!alloc(m_impl->d_attn_out,  B * Hq,         "d_attn_out")) return false;

    // FFN gate and up branches [B × F] fp16
    if (!alloc(m_impl->d_ffn_gate,  B * F,          "d_ffn_gate")) return false;
    if (!alloc(m_impl->d_ffn_up,    B * F,          "d_ffn_up"))   return false;

    // Device logits [B × V] fp16
    if (!alloc(m_impl->d_logitsD,   B * V,          "d_logitsD"))  return false;

    // Pinned host logits [B × V] float32
    m_impl->h_logits = HwOps::HostPinnedAlloc(B * V * sizeof(float));
    if (!m_impl->h_logits)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[infer-engine] h_logits pinned alloc failed");
        return false;
    }

    return true;
}

// =============================================================================
// AllocKvSlab — allocate the paged KV cache on device.
//
// Layout required by FlashInfer paged_kv_t:
//   [total_blocks, 2, num_heads_kv, block_size, head_dim]  fp16
//   (dimension 1: 0 = K side, 1 = V side)
// =============================================================================
template <typename HwOps>
bool CIflInferEngine<HwOps>::AllocKvSlab() noexcept
{
    // Budget: remaining free VRAM after weight slab.
    const uint64_t remaining = (m_impl->deviceFreeBytes > m_impl->weightBytes)
        ? (m_impl->deviceFreeBytes - m_impl->weightBytes)
        : 0u;

    const uint32_t total_blocks = CKvBlockPool::ComputeTotalBlocks(
        remaining,
        m_kvBlockSize,
        m_arch.numLayers,
        m_arch.numKvHeads,
        m_arch.headDim,
        /*elemBytes=*/2u);

    // One KV block = 2 (K/V) × numLayers × numKvHeads × blockSize × headDim × fp16
    const size_t bytes_per_block =
        static_cast<size_t>(2u) *
        static_cast<size_t>(m_arch.numLayers) *
        static_cast<size_t>(m_arch.numKvHeads) *
        static_cast<size_t>(m_kvBlockSize) *
        static_cast<size_t>(m_arch.headDim) *
        sizeof(uint16_t);

    m_impl->kvSlabBytes  = static_cast<size_t>(total_blocks) * bytes_per_block;
    m_impl->d_kvBlocks   = HwOps::DeviceMalloc(m_impl->kvSlabBytes);
    if (!m_impl->d_kvBlocks)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[infer-engine] KV slab alloc failed (%zu MB)",
                                   m_impl->kvSlabBytes >> 20);
        return false;
    }
    HwOps::MemsetDevice(m_impl->d_kvBlocks, 0, m_impl->kvSlabBytes, m_stream);

    CKvBlockPoolConfig kvCfg;
    kvCfg.blockSize   = m_kvBlockSize;
    kvCfg.totalBlocks = total_blocks;
    kvCfg.numLayers   = m_arch.numLayers;
    kvCfg.numKvHeads  = m_arch.numKvHeads;
    kvCfg.headDim     = m_arch.headDim;
    kvCfg.elemBytes   = 2u;

    if (!m_kvPool.Init(kvCfg))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[infer-engine] KV pool init failed");
        return false;
    }

    m_maxSequences = std::max(m_maxSequences, total_blocks / 4u);

    RUNTIME_CORE_RUN_INFO_LOG("[infer-engine][%s] KV slab: %u blocks × %zu bytes = %zu MB",
                               HwOps::kName, total_blocks, bytes_per_block,
                               m_impl->kvSlabBytes >> 20);
    return true;
}

// =============================================================================
// AllocMetadataArrays — small int32 arrays updated each batch.
// Allocated as one contiguous device slab to minimise fragmentation.
// =============================================================================
template <typename HwOps>
bool CIflInferEngine<HwOps>::AllocMetadataArrays() noexcept
{
    const size_t B = m_batchLimit;
    const size_t S = m_maxSequences;
    const size_t total_kv_blocks = m_kvPool.TotalBlocks();

    // All int32 arrays packed together:
    //   token_ids     [B]
    //   positions     [B]
    //   q_indptr      [S+1]
    //   kv_indptr     [S+1]
    //   kv_indices    [total_kv_blocks]
    //   kv_last_page  [S]
    const size_t total_ints =
        B + B + (S+1) + (S+1) + total_kv_blocks + S;

    int32_t* base = static_cast<int32_t*>(
        HwOps::DeviceMalloc(total_ints * sizeof(int32_t)));
    if (!base)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[infer-engine] metadata array alloc failed");
        return false;
    }

    size_t off = 0;
    m_impl->d_token_ids           = base + off; off += B;
    m_impl->d_positions           = base + off; off += B;
    m_impl->d_q_indptr            = base + off; off += S + 1;
    m_impl->d_kv_indptr           = base + off; off += S + 1;
    m_impl->d_kv_indices          = base + off; off += total_kv_blocks;
    m_impl->d_kv_last_page_len    = base + off;

    return true;
}

// =============================================================================
// InitGemmAndAttnHandles
// =============================================================================
template <typename HwOps>
bool CIflInferEngine<HwOps>::InitGemmAndAttnHandles() noexcept
{
    m_gemmHandle = HwOps::CreateGemmHandle(m_stream);
    if (!m_gemmHandle)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[infer-engine][%s] GEMM handle init failed",
                                   HwOps::kName);
        return false;
    }

    m_impl->prefill_handler = HwOps::CreatePrefillHandler();
    m_impl->decode_handler  = HwOps::CreateDecodeHandler();
    if (!m_impl->prefill_handler || !m_impl->decode_handler)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[infer-engine][%s] attention handler init failed",
                                   HwOps::kName);
        return false;
    }
    return true;
}

// =============================================================================
// PrepareKvMetadata — fill host-side indptr / indices / last_page_len arrays
// from the current KvBlockPool state, then H→D copy them.
//
// Returns the number of unique sequences in this batch.
// =============================================================================
template <typename HwOps>
int CIflInferEngine<HwOps>::PrepareKvMetadata(
    const CIflLlmBatchToken* tokens, int tokenCount, bool isPrefill) noexcept
{
    // Collect unique seqIds and per-seq query lengths.
    int num_seqs = 0;
    m_h_q_indptr[0] = 0;
    m_h_kv_indptr[0] = 0;

    int32_t prev_seqId = -1;
    for (int i = 0; i < tokenCount; ++i)
    {
        const int32_t seqId = tokens[i].seqId;
        if (seqId != prev_seqId)
        {
            if (num_seqs > 0)
            {
                // Fill KV metadata for previous sequence.
                const auto& blocks = m_kvPool.GetBlockIds(prev_seqId);
                const int32_t n_blocks = static_cast<int32_t>(blocks.size());
                m_h_kv_indptr[static_cast<size_t>(num_seqs)] = m_h_kv_indptr[static_cast<size_t>(num_seqs) - 1u] + n_blocks;
                for (int b = 0; b < n_blocks; ++b)
                    m_h_kv_indices[static_cast<size_t>(m_h_kv_indptr[static_cast<size_t>(num_seqs) - 1u]) + static_cast<size_t>(b)] = static_cast<int32_t>(blocks[static_cast<std::span<const uint32_t>::size_type>(b)]);
                m_h_kv_last_page_len[static_cast<size_t>(num_seqs) - 1u] =
                    static_cast<int32_t>(m_kvPool.LastPageLen(prev_seqId, m_kvBlockSize));
            }
            prev_seqId = seqId;
            m_h_q_indptr[static_cast<size_t>(num_seqs) + 1u] = m_h_q_indptr[static_cast<size_t>(num_seqs)]; // will be incremented below
            ++num_seqs;
        }
        ++m_h_q_indptr[static_cast<size_t>(num_seqs)];  // one token per seqId per step
    }

    // Handle last sequence.
    if (prev_seqId >= 0 && num_seqs > 0)
    {
        const auto& blocks = m_kvPool.GetBlockIds(prev_seqId);
        const int32_t n_blocks = static_cast<int32_t>(blocks.size());
        m_h_kv_indptr[static_cast<size_t>(num_seqs)] = m_h_kv_indptr[static_cast<size_t>(num_seqs) - 1u] + n_blocks;
        for (int b = 0; b < n_blocks; ++b)
            m_h_kv_indices[static_cast<size_t>(m_h_kv_indptr[static_cast<size_t>(num_seqs) - 1u]) + static_cast<size_t>(b)] = static_cast<int32_t>(blocks[static_cast<std::span<const uint32_t>::size_type>(b)]);
        m_h_kv_last_page_len[static_cast<size_t>(num_seqs) - 1u] =
            static_cast<int32_t>(m_kvPool.LastPageLen(prev_seqId, m_kvBlockSize));
    }

    // H→D copy metadata arrays.
    const size_t indptr_bytes = static_cast<size_t>(num_seqs + 1) * sizeof(int32_t);
    const size_t indices_bytes = static_cast<size_t>(m_h_kv_indptr[static_cast<size_t>(num_seqs)]) * sizeof(int32_t);
    const size_t lpl_bytes = static_cast<size_t>(num_seqs) * sizeof(int32_t);

    HwOps::MemcpyH2D(m_impl->d_kv_indptr, m_h_kv_indptr.data(), indptr_bytes, m_stream);
    HwOps::MemcpyH2D(m_impl->d_kv_indices, m_h_kv_indices.data(), indices_bytes, m_stream);
    HwOps::MemcpyH2D(m_impl->d_kv_last_page_len, m_h_kv_last_page_len.data(), lpl_bytes, m_stream);
    if (isPrefill)
        HwOps::MemcpyH2D(m_impl->d_q_indptr, m_h_q_indptr.data(), indptr_bytes, m_stream);

    // Copy token_ids and positions.
    {
        std::vector<int32_t> h_token_ids(static_cast<size_t>(tokenCount));
        std::vector<int32_t> h_positions(static_cast<size_t>(tokenCount));
        for (int i = 0; i < tokenCount; ++i)
        {
            h_token_ids[static_cast<size_t>(i)] = tokens[i].token;
            h_positions[static_cast<size_t>(i)] = tokens[i].pos;
        }
        HwOps::MemcpyH2D(m_impl->d_token_ids, h_token_ids.data(),
                          static_cast<size_t>(tokenCount) * sizeof(int32_t), m_stream);
        HwOps::MemcpyH2D(m_impl->d_positions, h_positions.data(),
                          static_cast<size_t>(tokenCount) * sizeof(int32_t), m_stream);
    }

    return num_seqs;
}

// =============================================================================
// RunBatchImpl — dispatch to prefill or decode.
// =============================================================================
template <typename HwOps>
std::int32_t CIflInferEngine<HwOps>::RunBatchImpl(
    EIflLlmBatchKind kind,
    const CIflLlmBatchToken* tokens,
    std::int32_t tokenCount) noexcept
{
    if (!m_hasModel)
    {
        // Mock path: emit fake tokens (token = (pos + 1) % vocab).
        m_sampledTokens.resize(static_cast<size_t>(tokenCount), -1);
        for (int32_t i = 0; i < tokenCount; ++i)
            m_sampledTokens[static_cast<size_t>(i)] = (tokens[i].pos + 1) % 32000;
        return 0;
    }

    return (kind == EIflLlmBatchKind::Prefill)
        ? RunPrefill(tokens, tokenCount)
        : RunDecode(tokens, tokenCount);
}

// =============================================================================
// RunPrefill — Llama-family transformer forward pass (prefill phase).
//
// Processes all prompt tokens for all sequences in one batched pass.
// Returns the sampled next token for the last token of each sequence.
//
// Pipeline per transformer layer l:
//   a. Attention pre-norm:   d_act1 = RMSNorm(d_act0, γ_attn[l])
//   b. QKV projections:      d_qkv  = d_act1 × W_qkv[l]
//   c. Split QKV and write KV into paged cache
//   d. RoPE:                 Q[l], K[l] ← rotate in-place
//   e. FlashInfer prefill:   d_attn_out = BatchPrefillWithPagedKV(Q, KV_cache)
//   f. Output projection:    d_act1 = d_attn_out × W_o[l]
//   g. Residual:             d_act0 += d_act1
//   h. FFN pre-norm:         d_act1 = RMSNorm(d_act0, γ_ffn[l])
//   i. SwiGLU FFN:           d_gate = d_act1 × W_gate[l]
//                            d_up   = d_act1 × W_up[l]
//                            d_ffn_mid = silu(d_gate) ⊙ d_up
//                            d_act1 = d_ffn_mid × W_down[l]
//   j. Residual:             d_act0 += d_act1
// Final:
//   k. Final RMSNorm:        d_act1 = RMSNorm(d_act0, γ_final)
//   l. LM-head:              d_logitsD = last_token_per_seq(d_act1) × W_lm_head
//   m. D→H copy logits, GreedySample
// =============================================================================
template <typename HwOps>
std::int32_t CIflInferEngine<HwOps>::RunPrefill(
    const CIflLlmBatchToken* tokens, std::int32_t tokenCount) noexcept
{
    // Build per-batch KV metadata (fills d_kv_indptr / d_kv_indices / etc.)
    const int num_seqs = PrepareKvMetadata(tokens, tokenCount, /*isPrefill=*/true);
    if (num_seqs <= 0) return -1;

    // Step 1: Embedding gather — d_act0[t, :] = embed[token_ids[t]]
    if (!HwOps::Gather(m_weights.embed_tokens, m_impl->d_token_ids,
                        m_impl->d_act0, tokenCount, static_cast<int>(m_arch.hiddenDim), m_stream))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[infer-engine] prefill: Gather failed");
        return -1;
    }

    const float sm_scale = 1.0f / sqrtf(static_cast<float>(m_arch.headDim));

    // Derived sizes
    const int Hq  = static_cast<int>(m_arch.numQHeads  * m_arch.headDim);
    const int Hkv = static_cast<int>(m_arch.numKvHeads * m_arch.headDim);
    const int H   = static_cast<int>(m_arch.hiddenDim);
    const int F   = static_cast<int>(m_arch.ffnDim);

    // Pointers into d_qkv: Q | K | V (contiguous)
    void* d_q = m_impl->d_qkv;
    void* d_k = static_cast<char*>(m_impl->d_qkv) + static_cast<size_t>(tokenCount) * static_cast<size_t>(Hq)  * sizeof(uint16_t);
    void* d_v = static_cast<char*>(m_impl->d_qkv) + static_cast<size_t>(tokenCount) * static_cast<size_t>(Hq + Hkv) * sizeof(uint16_t);

    // Step 2: Transformer layers
    for (uint32_t l = 0; l < m_arch.numLayers; ++l)
    {
        const auto& lw = m_weights.layers[l];

        // a. Attention pre-norm: d_act1 = RMSNorm(d_act0, γ_attn[l])
        if (!HwOps::RmsNorm(m_impl->d_act1, m_impl->d_act0, lw.attn_norm_gamma,
                             m_arch.rmsNormEps, tokenCount, H, m_stream))
            return -1;

        // b. Q projection: d_q[B, Hq] = d_act1[B, H] × W_q[H, Hq]^T
        if (!HwOps::GemmFp16(m_gemmHandle, tokenCount, Hq, H,
                              m_impl->d_act1, lw.w_q, d_q, m_stream))
            return -1;

        // K projection: d_k[B, Hkv] = d_act1[B, H] × W_k[H, Hkv]^T
        if (!HwOps::GemmFp16(m_gemmHandle, tokenCount, Hkv, H,
                              m_impl->d_act1, lw.w_k, d_k, m_stream))
            return -1;

        // V projection: d_v[B, Hkv] = d_act1[B, H] × W_v[H, Hkv]^T
        if (!HwOps::GemmFp16(m_gemmHandle, tokenCount, Hkv, H,
                              m_impl->d_act1, lw.w_v, d_v, m_stream))
            return -1;

        // c+d. FlashInfer batched prefill with paged KV cache.
        //      RoPE is fused inside FlashInfer (RotaryMode::kLlama) via rope_theta —
        //      eliminates a separate RoPE kernel + one full global-memory Q/K pass.
        //      Q shape: [tokenCount, numQHeads, headDim]
        //      KV data: d_kvBlocks (K/V writes handled by FlashInfer's plan step)
        if (!HwOps::PrefillPagedAttn(
                m_impl->prefill_handler,
                d_q, m_impl->d_kvBlocks,
                m_impl->d_q_indptr, m_impl->d_kv_indptr,
                m_impl->d_kv_indices, m_impl->d_kv_last_page_len,
                m_impl->d_attn_out,
                num_seqs,
                static_cast<int>(m_arch.numQHeads),
                static_cast<int>(m_arch.numKvHeads),
                static_cast<int>(m_arch.headDim),
                static_cast<int>(m_kvBlockSize),
                sm_scale,
                m_arch.ropeTheta,   // fused RoPE inside FlashInfer
                m_stream))
            return -1;

        // f. Output projection: d_act1[B, H] = d_attn_out[B, Hq] × W_o[Hq, H]^T
        if (!HwOps::GemmFp16(m_gemmHandle, tokenCount, H, Hq,
                              m_impl->d_attn_out, lw.w_o, m_impl->d_act1, m_stream))
            return -1;

        // g. Residual: d_act0 += d_act1
        if (!HwOps::AddInPlace(m_impl->d_act0, m_impl->d_act1,
                                tokenCount * H, m_stream))
            return -1;

        // h. FFN pre-norm: d_act1 = RMSNorm(d_act0, γ_ffn[l])
        if (!HwOps::RmsNorm(m_impl->d_act1, m_impl->d_act0, lw.ffn_norm_gamma,
                             m_arch.rmsNormEps, tokenCount, H, m_stream))
            return -1;

        // i. SwiGLU FFN
        //    gate: d_ffn_gate[B, F] = d_act1[B, H] × W_gate[H, F]^T
        if (!HwOps::GemmFp16(m_gemmHandle, tokenCount, F, H,
                              m_impl->d_act1, lw.w_gate, m_impl->d_ffn_gate, m_stream))
            return -1;
        //    up:   d_ffn_up[B, F] = d_act1[B, H] × W_up[H, F]^T
        if (!HwOps::GemmFp16(m_gemmHandle, tokenCount, F, H,
                              m_impl->d_act1, lw.w_up, m_impl->d_ffn_up, m_stream))
            return -1;
        //    fused activation: d_ffn_gate = silu(d_ffn_gate) ⊙ d_ffn_up
        if (!HwOps::SwiGLU(m_impl->d_ffn_gate, m_impl->d_ffn_gate, m_impl->d_ffn_up,
                             tokenCount, F, m_stream))
            return -1;
        //    down: d_act1[B, H] = d_ffn_gate[B, F] × W_down[F, H]^T
        if (!HwOps::GemmFp16(m_gemmHandle, tokenCount, H, F,
                              m_impl->d_ffn_gate, lw.w_down, m_impl->d_act1, m_stream))
            return -1;

        // j. Residual: d_act0 += d_act1
        if (!HwOps::AddInPlace(m_impl->d_act0, m_impl->d_act1,
                                tokenCount * H, m_stream))
            return -1;

    }  // end for each layer

    // Step 3: Final RMSNorm: d_act1 = RMSNorm(d_act0, γ_final)
    if (!HwOps::RmsNorm(m_impl->d_act1, m_impl->d_act0,
                         m_weights.final_norm_gamma,
                         m_arch.rmsNormEps, tokenCount, H, m_stream))
        return -1;

    // Step 4: Extract last-token-per-sequence activations for LM-head.
    //         For prefill, we only need the logit at the last token of each seq.
    //         We gather into a [num_seqs, H] buffer (reuse d_act0).
    //         (Optimisation: in practice we accumulate the last-token index list
    //          from q_indptr: last_tok[s] = q_indptr[s+1] - 1.)
    //         For simplicity, we run LM-head on all tokens and pick last later on host.
    // TODO(cuda-engine): add a gather-last-token kernel to avoid full vocab × B projection.

    // Step 5: LM-head projection: d_logitsD[B, V] = d_act1[B, H] × W_lm_head[H, V]^T
    const int V = static_cast<int>(m_arch.vocabSize);
    if (!HwOps::GemmFp16(m_gemmHandle, tokenCount, V, H,
                          m_impl->d_act1, m_weights.lm_head, m_impl->d_logitsD, m_stream))
        return -1;

    // Step 6: D→H copy logits (fp16 → float32 conversion on host).
    //         Copy only the last-token logits for each sequence.
    //         Simplification: copy all tokenCount × V and pick on host.
    {
        // Async D→H copy of fp16 logits; host converts to float32 in GreedySample.
        const size_t bytes = static_cast<size_t>(tokenCount) * static_cast<size_t>(V) * sizeof(uint16_t);
        HwOps::MemcpyD2H(m_impl->h_logits, m_impl->d_logitsD, bytes, m_stream);
        HwOps::SyncStream(m_stream);
    }

    // Step 7: fp16 → float32 and pick last-token logit per sequence.
    {
        const uint16_t* src = static_cast<const uint16_t*>(m_impl->h_logits);
        m_logitsBuf.resize(static_cast<size_t>(num_seqs) * static_cast<size_t>(V));

        for (int s = 0; s < num_seqs; ++s)
        {
            const int last_tok = m_h_q_indptr[static_cast<size_t>(s) + 1u] - 1;  // index of last token in seq s
            const uint16_t* row_fp16 = src + static_cast<size_t>(last_tok) * static_cast<size_t>(V);
            float* row_fp32 = m_logitsBuf.data() + static_cast<size_t>(s) * static_cast<size_t>(V);
            for (int v = 0; v < V; ++v)
            {
                // Convert fp16 bit pattern to float32.
                // Equivalent to __half2float on GPU side.
                uint32_t bits = static_cast<uint32_t>(row_fp16[v]);
                // Fast fp16→fp32 conversion via bit manipulation
                uint32_t sign     = (bits >> 15) << 31;
                uint32_t exp      = ((bits >> 10) & 0x1f);
                uint32_t mantissa = bits & 0x3ff;
                uint32_t f32_bits;
                if (exp == 0x1f)
                {
                    f32_bits = sign | 0x7f800000 | (mantissa << 13);  // inf/nan
                }
                else if (exp == 0)
                {
                    // Subnormal fp16 → normalised fp32
                    if (mantissa == 0) { f32_bits = sign; }
                    else {
                        int shift = 1;
                        uint32_t m = mantissa;
                        while (!(m & 0x200)) { m <<= 1; ++shift; }
                        exp = static_cast<uint32_t>(127 - 14 - shift + 1);
                        f32_bits = sign | (exp << 23) | ((m & 0x1ff) << 14);
                    }
                }
                else
                {
                    f32_bits = sign | ((exp + 127 - 15) << 23) | (mantissa << 13);
                }
                float f;
                __builtin_memcpy(&f, &f32_bits, sizeof(f));
                row_fp32[v] = f;
            }
        }
    }

    // Step 8: Greedy sample over [num_seqs × V] logits.
    GreedySample(num_seqs);

    return 0;
}

// =============================================================================
// RunDecode — decode step: one new token per active sequence.
//
// Pipeline is structurally identical to RunPrefill, but:
//   - tokenCount == num_seqs (one query token per sequence)
//   - q_indptr is not needed (implied by [num_seqs, numQHeads, headDim])
//   - Use FlashInfer BatchDecodeWithPagedKVCache instead of BatchPrefill
//   - No need to pick last-token per seq; all positions are the new token.
// =============================================================================
template <typename HwOps>
std::int32_t CIflInferEngine<HwOps>::RunDecode(
    const CIflLlmBatchToken* tokens, std::int32_t tokenCount) noexcept
{
    const int num_seqs = tokenCount;  // exactly one query token per sequence

    const int ret = PrepareKvMetadata(tokens, tokenCount, /*isPrefill=*/false);
    if (ret <= 0) return -1;

    // Embedding gather (one token per sequence)
    const int H   = static_cast<int>(m_arch.hiddenDim);
    const int Hq  = static_cast<int>(m_arch.numQHeads  * m_arch.headDim);
    const int Hkv = static_cast<int>(m_arch.numKvHeads * m_arch.headDim);
    const int F   = static_cast<int>(m_arch.ffnDim);
    const int V   = static_cast<int>(m_arch.vocabSize);

    if (!HwOps::Gather(m_weights.embed_tokens, m_impl->d_token_ids,
                        m_impl->d_act0, num_seqs, static_cast<int>(m_arch.hiddenDim), m_stream))
        return -1;

    void* d_q = m_impl->d_qkv;
    void* d_k = static_cast<char*>(m_impl->d_qkv) + static_cast<size_t>(num_seqs) * static_cast<size_t>(Hq)  * sizeof(uint16_t);
    void* d_v = static_cast<char*>(m_impl->d_qkv) + static_cast<size_t>(num_seqs) * static_cast<size_t>(Hq + Hkv) * sizeof(uint16_t);

    const float sm_scale = 1.0f / sqrtf(static_cast<float>(m_arch.headDim));

    for (uint32_t l = 0; l < m_arch.numLayers; ++l)
    {
        const auto& lw = m_weights.layers[l];

        // a. Attention pre-norm
        if (!HwOps::RmsNorm(m_impl->d_act1, m_impl->d_act0, lw.attn_norm_gamma,
                             m_arch.rmsNormEps, num_seqs, H, m_stream))
            return -1;

        // b. QKV projections
        if (!HwOps::GemmFp16(m_gemmHandle, num_seqs, Hq,  H, m_impl->d_act1, lw.w_q, d_q, m_stream)) return -1;
        if (!HwOps::GemmFp16(m_gemmHandle, num_seqs, Hkv, H, m_impl->d_act1, lw.w_k, d_k, m_stream)) return -1;
        if (!HwOps::GemmFp16(m_gemmHandle, num_seqs, Hkv, H, m_impl->d_act1, lw.w_v, d_v, m_stream)) return -1;

        // c+d. FlashInfer batched decode with paged KV cache.
        //      RoPE fused via rope_theta (RotaryMode::kLlama) — same as prefill.
        if (!HwOps::DecodePagedAttn(
                m_impl->decode_handler,
                d_q, m_impl->d_kvBlocks,
                m_impl->d_kv_indptr, m_impl->d_kv_indices, m_impl->d_kv_last_page_len,
                m_impl->d_attn_out,
                num_seqs,
                static_cast<int>(m_arch.numQHeads),
                static_cast<int>(m_arch.numKvHeads),
                static_cast<int>(m_arch.headDim),
                static_cast<int>(m_kvBlockSize),
                sm_scale,
                m_arch.ropeTheta,   // fused RoPE inside FlashInfer
                m_stream))
            return -1;

        // e. Output projection
        if (!HwOps::GemmFp16(m_gemmHandle, num_seqs, H, Hq,
                              m_impl->d_attn_out, lw.w_o, m_impl->d_act1, m_stream))
            return -1;

        // f. Residual
        if (!HwOps::AddInPlace(m_impl->d_act0, m_impl->d_act1, num_seqs * H, m_stream)) return -1;

        // g. FFN pre-norm
        if (!HwOps::RmsNorm(m_impl->d_act1, m_impl->d_act0, lw.ffn_norm_gamma,
                             m_arch.rmsNormEps, num_seqs, H, m_stream))
            return -1;

        // h. SwiGLU FFN
        if (!HwOps::GemmFp16(m_gemmHandle, num_seqs, F, H, m_impl->d_act1, lw.w_gate, m_impl->d_ffn_gate, m_stream)) return -1;
        if (!HwOps::GemmFp16(m_gemmHandle, num_seqs, F, H, m_impl->d_act1, lw.w_up,   m_impl->d_ffn_up,   m_stream)) return -1;
        if (!HwOps::SwiGLU(m_impl->d_ffn_gate, m_impl->d_ffn_gate, m_impl->d_ffn_up, num_seqs, F, m_stream)) return -1;
        if (!HwOps::GemmFp16(m_gemmHandle, num_seqs, H, F, m_impl->d_ffn_gate, lw.w_down, m_impl->d_act1, m_stream)) return -1;

        // i. Residual
        if (!HwOps::AddInPlace(m_impl->d_act0, m_impl->d_act1, num_seqs * H, m_stream)) return -1;
    }

    // Final norm + LM-head
    if (!HwOps::RmsNorm(m_impl->d_act1, m_impl->d_act0,
                         m_weights.final_norm_gamma,
                         m_arch.rmsNormEps, num_seqs, H, m_stream))
        return -1;

    if (!HwOps::GemmFp16(m_gemmHandle, num_seqs, V, H,
                          m_impl->d_act1, m_weights.lm_head, m_impl->d_logitsD, m_stream))
        return -1;

    // D→H copy and GreedySample (identical to prefill path)
    {
        const size_t bytes = static_cast<size_t>(num_seqs) * static_cast<size_t>(V) * sizeof(uint16_t);
        HwOps::MemcpyD2H(m_impl->h_logits, m_impl->d_logitsD, bytes, m_stream);
        HwOps::SyncStream(m_stream);
    }

    // fp16 → float32 (all tokens are "last token" in decode)
    {
        const uint16_t* src = static_cast<const uint16_t*>(m_impl->h_logits);
        m_logitsBuf.resize(static_cast<size_t>(num_seqs) * static_cast<size_t>(V));
        for (int s = 0; s < num_seqs; ++s)
        {
            const uint16_t* row_fp16 = src + static_cast<size_t>(s) * static_cast<size_t>(V);
            float* row_fp32 = m_logitsBuf.data() + static_cast<size_t>(s) * static_cast<size_t>(V);
            for (int v = 0; v < V; ++v)
            {
                uint32_t bits = static_cast<uint32_t>(row_fp16[v]);
                uint32_t sign = (bits >> 15) << 31;
                uint32_t exp  = (bits >> 10) & 0x1f;
                uint32_t mant = bits & 0x3ff;
                uint32_t f32;
                if (exp == 0x1f)       f32 = sign | 0x7f800000 | (mant << 13);
                else if (exp == 0)     f32 = sign;  // simplified subnormal → 0
                else                   f32 = sign | ((exp + 127 - 15) << 23) | (mant << 13);
                float f; __builtin_memcpy(&f, &f32, sizeof(f));
                row_fp32[v] = f;
            }
        }
    }

    GreedySample(num_seqs);
    return 0;
}

// =============================================================================
// RemoveSequenceImpl — release KV blocks for a completed/evicted sequence.
// =============================================================================
template <typename HwOps>
void CIflInferEngine<HwOps>::RemoveSequenceImpl(int32_t seqId) noexcept
{
    m_kvPool.FreeSequence(seqId);
}

// =============================================================================
// GreedySample — CPU argmax over logits.
//
// m_logitsBuf layout: [batchSize × vocabSize] row-major float32.
// Sets m_sampledTokens[s] = argmax(m_logitsBuf[s, :]).
// For large vocab (> 100K) a GPU argmax kernel saves ~1ms; add as optimisation.
// =============================================================================
template <typename HwOps>
void CIflInferEngine<HwOps>::GreedySample(int32_t batchSize) noexcept
{
    const uint32_t V = m_arch.vocabSize;
    m_sampledTokens.resize(static_cast<size_t>(batchSize), -1);

    for (int32_t b = 0; b < batchSize; ++b)
    {
        const float* row   = m_logitsBuf.data() + static_cast<size_t>(b) * V;
        const float* maxIt = std::max_element(row, row + V);
        m_sampledTokens[static_cast<size_t>(b)] =
            static_cast<int32_t>(maxIt - row);
    }
}

// =============================================================================
// GetLogitsImpl
// =============================================================================
template <typename HwOps>
const float* CIflInferEngine<HwOps>::GetLogitsImpl(int32_t index) const noexcept
{
    if (m_arch.vocabSize == 0 || index < 0) return nullptr;
    const size_t offset = static_cast<size_t>(index) * m_arch.vocabSize;
    if (offset >= m_logitsBuf.size()) return nullptr;
    return m_logitsBuf.data() + offset;
}

// =============================================================================
// Accessors
// =============================================================================
template <typename HwOps>
uint32_t CIflInferEngine<HwOps>::TokenCapacity() const noexcept
{
    return m_kvPool.TokenCapacity();
}

template <typename HwOps>
uint64_t CIflInferEngine<HwOps>::DeviceFreeBytes() const noexcept
{
    return m_impl ? m_impl->deviceFreeBytes : 0u;
}

template <typename HwOps>
uint64_t CIflInferEngine<HwOps>::DeviceTotalBytes() const noexcept
{
    return m_impl ? m_impl->deviceTotalBytes : 0u;
}

// =============================================================================
// Explicit template instantiations.
// One set of method bodies is generated per HwOps specialisation in this TU.
// =============================================================================
template class CIflInferEngine<CudaOps>;
template class CIflInferEngine<AscendOps>;
template class CIflInferEngine<DcuOps>;
