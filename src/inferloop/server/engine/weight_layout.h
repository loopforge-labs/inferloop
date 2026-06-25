// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstddef>
#include <cstdint>

// =============================================================================
// weight_layout.h — Device weight pointer layout for transformer inference.
//
// All pointers reference device (GPU/NPU) memory slabs allocated by
// CIflInferEngine. Pointers are typed as void* to remain hardware-agnostic
// (fp16 on device, but the specific device type depends on HwOps).
// =============================================================================

// Per-transformer-layer weight pointers (Qwen2/LLaMA-style architecture).
struct CLayerWeights
{
    void* attn_norm_gamma{nullptr};  // RMSNorm γ before attention
    void* w_q{nullptr};              // Query projection [H, numQHeads * headDim]
    void* w_k{nullptr};              // Key projection   [H, numKvHeads * headDim]
    void* w_v{nullptr};              // Value projection [H, numKvHeads * headDim]
    void* w_o{nullptr};              // Output projection [numQHeads * headDim, H]
    void* ffn_norm_gamma{nullptr};   // RMSNorm γ before FFN
    void* w_gate{nullptr};           // FFN gate branch [H, ffnDim]
    void* w_up{nullptr};             // FFN up branch   [H, ffnDim]
    void* w_down{nullptr};           // FFN down branch [ffnDim, H]
};

// Full model weight layout (non-layer + per-layer).
struct CIflModelWeights
{
    void* embed_tokens{nullptr};      // Token embedding table [vocabSize, hiddenDim]
    void* final_norm_gamma{nullptr};  // Final RMSNorm γ
    void* lm_head{nullptr};           // LM head projection [hiddenDim, vocabSize]

    // Per-layer weights array (numLayers entries).
    // Allocated on the host via new[]; device pointers within each
    // CLayerWeights point into the contiguous d_weights device slab.
    CLayerWeights* layers{nullptr};
    uint32_t       numLayers{0};

    CIflModelWeights() = default;
    ~CIflModelWeights() { delete[] layers; }

    CIflModelWeights(const CIflModelWeights&)            = delete;
    CIflModelWeights& operator=(const CIflModelWeights&) = delete;
    CIflModelWeights(CIflModelWeights&&)                 = delete;
    CIflModelWeights& operator=(CIflModelWeights&&)      = delete;

    [[nodiscard]] bool Allocate(uint32_t n) noexcept
    {
        delete[] layers;
        layers    = new (std::nothrow) CLayerWeights[n]{};
        numLayers = layers ? n : 0u;
        return layers != nullptr;
    }
};
