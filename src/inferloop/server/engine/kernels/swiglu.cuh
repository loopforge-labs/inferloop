// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

// SwiGLU activation CUDA kernel (TRT-LLM adapted, Apache-2.0).
// Fused: gate_out[i] = silu(gate[i]) * up[i]
#pragma once

#ifdef INFERLOOP_HAS_CUDA_RUNTIME
#include <cuda_fp16.h>
#include <cuda_runtime.h>

__device__ __forceinline__ float silu(float x)
{
    return x / (1.f + expf(-x));
}

// batchSize × ffnDim elements; one thread per element.
__global__ void swiglu_kernel(
    __half* __restrict__ gate_out,    // in: gate values, out: silu(gate)*up
    const __half* __restrict__ up,    // up branch
    int n)                             // total elements = batchSize × ffnDim
{
    const int idx = static_cast<int>(blockIdx.x) * static_cast<int>(blockDim.x) +
                    static_cast<int>(threadIdx.x);
    if (idx >= n) return;
    const float g = __half2float(gate_out[idx]);
    const float u = __half2float(up[idx]);
    gate_out[idx] = __float2half(silu(g) * u);
}
#endif // INFERLOOP_HAS_CUDA_RUNTIME
