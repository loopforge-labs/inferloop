// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

// Embedding gather CUDA kernel (InferLoop, Apache-2.0).
// out[b, :] = table[token_ids[b], :]
#pragma once

#ifdef INFERLOOP_HAS_CUDA_RUNTIME
#include <cuda_fp16.h>
#include <cuda_runtime.h>

// One block per token; threads cooperate over hiddenDim.
__global__ void gather_embedding_kernel(
    __half* __restrict__ out,              // [batchSize, hiddenDim]
    const __half* __restrict__ table,      // [vocabSize, hiddenDim]
    const int* __restrict__ token_ids,     // [batchSize]
    int hiddenDim)
{
    const int token = static_cast<int>(blockIdx.x);
    const int tid   = static_cast<int>(threadIdx.x);
    const int tok_id = token_ids[token];

    for (int i = tid; i < hiddenDim; i += static_cast<int>(blockDim.x))
        out[token * hiddenDim + i] = table[tok_id * hiddenDim + i];
}
#endif // INFERLOOP_HAS_CUDA_RUNTIME
