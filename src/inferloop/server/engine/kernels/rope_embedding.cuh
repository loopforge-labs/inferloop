// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

// RoPE embedding CUDA kernel (TRT-LLM adapted, Apache-2.0).
// Applied to Q and K tensors before attention.
#pragma once

#ifdef INFERLOOP_HAS_CUDA_RUNTIME
#include <cuda_fp16.h>
#include <cuda_runtime.h>
#include <cmath>

// In-place RoPE: rotate pairs of elements in the head dimension.
// Layout: [batchSize, numHeads, headDim]  fp16
__global__ void rope_embedding_kernel(
    __half* __restrict__ qk,    // Q or K tensor to rotate in-place
    const int* __restrict__ positions,  // absolute token positions [batchSize]
    int numHeads,
    int headDim,
    float ropeTheta)
{
    const int token = static_cast<int>(blockIdx.x);
    const int head  = static_cast<int>(blockIdx.y);
    const int pair  = static_cast<int>(threadIdx.x);  // pair index in [0, headDim/2)

    if (pair >= headDim / 2) return;

    const int pos = positions[token];
    const int base = (token * numHeads + head) * headDim;

    const float theta = static_cast<float>(pos) /
        powf(ropeTheta, 2.f * static_cast<float>(pair) / static_cast<float>(headDim));
    const float cos_v = cosf(theta);
    const float sin_v = sinf(theta);

    const float x0 = __half2float(qk[base + pair * 2]);
    const float x1 = __half2float(qk[base + pair * 2 + 1]);

    qk[base + pair * 2]     = __float2half(x0 * cos_v - x1 * sin_v);
    qk[base + pair * 2 + 1] = __float2half(x0 * sin_v + x1 * cos_v);
}
#endif // INFERLOOP_HAS_CUDA_RUNTIME
