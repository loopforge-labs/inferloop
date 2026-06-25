// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

// RMSNorm CUDA kernel (TRT-LLM adapted, Apache-2.0).
// Real implementation compiled only when INFERLOOP_HAS_CUDA_RUNTIME=1.
// The stub in hw_ops.h returns false in mock mode so this file is never
// reached without a real CUDA device.
#pragma once

#ifdef INFERLOOP_HAS_CUDA_RUNTIME
#include <cuda_fp16.h>
#include <cuda_runtime.h>

// Warp-level RMSNorm: one warp per row, fp16 input/output, fp32 gamma.
template <int WARP_SIZE = 32>
__global__ void rms_norm_kernel(
    __half* __restrict__ out,
    const __half* __restrict__ x,
    const float* __restrict__ gamma,
    float eps,
    int hiddenDim)
{
    const int row = static_cast<int>(blockIdx.x);
    const int tid = static_cast<int>(threadIdx.x);

    // Compute sum of squares across hiddenDim (partial sums per thread).
    float ss = 0.f;
    for (int i = tid; i < hiddenDim; i += WARP_SIZE)
    {
        float v = __half2float(x[row * hiddenDim + i]);
        ss += v * v;
    }
    // Warp reduce.
    for (int offset = WARP_SIZE / 2; offset > 0; offset >>= 1)
        ss += __shfl_down_sync(0xffffffff, ss, static_cast<unsigned>(offset));

    const float rms_inv = rsqrtf(ss / static_cast<float>(hiddenDim) + eps);

    // Scale.
    for (int i = tid; i < hiddenDim; i += WARP_SIZE)
    {
        float v = __half2float(x[row * hiddenDim + i]);
        out[row * hiddenDim + i] = __float2half(v * rms_inv * gamma[i]);
    }
}
#endif // INFERLOOP_HAS_CUDA_RUNTIME
