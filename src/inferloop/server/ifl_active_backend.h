// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// ---------------------------------------------------------------------------
// Compile-time backend selection (mutually exclusive, set by CMake).
//
// All hardware paths go through CIflInferEngine<HwOps>; the only difference
// is the HwOps policy class, which provides L2 device primitives at
// compile time (zero-overhead, no virtual calls).
//
//  INFERLOOP_USE_CUDA_ENGINE=1    → CIflInferEngine<CudaOps>    [NVIDIA — preferred]
//                                    L2: FlashInfer + cuBLAS + custom KV manager
//
//  INFERLOOP_USE_ASCEND_BACKEND=1 → CIflInferEngine<AscendOps>  [华为昇腾 — 信创]
//                                    L2: CANN BLAS + Ascend Attn op
//
//  INFERLOOP_USE_DCU_BACKEND=1    → CIflInferEngine<DcuOps>     [海光 DCU — 信创]
//                                    L2: rocBLAS + FlashAttn2-HIP
//
//  (neither)                      → CIflInferEngine<CudaOps>     [default — mock/stub]
//                                    No GPU SDK required; HwOps::DeviceMemInfo
//                                    returns false → mock timing path.
//
// ifl_ascend_backend.{h,cpp}, ifl_trt_backend.{h,cpp}, ifl_llama_backend.{h,cpp}
// are intentionally removed — those were L3 engine wrappers (MindIE / TRT-LLM /
// llama.cpp).  Hardware differences now live exclusively in engine/hw_ops.h
// policy structs.  llama.cpp is kept as an external vcpkg dependency for GGUF
// and model-format integration points.
// ---------------------------------------------------------------------------
#if defined(INFERLOOP_USE_CUDA_ENGINE) && INFERLOOP_USE_CUDA_ENGINE
    #include "ifl_cuda_engine.h"
    using CIflActiveLlmBackend = CIflCudaInferEngine;
#elif defined(INFERLOOP_USE_ASCEND_BACKEND) && INFERLOOP_USE_ASCEND_BACKEND
    #include "ifl_cuda_engine.h"    // template definition lives here for all HwOps
    using CIflActiveLlmBackend = CIflAscendInferEngine;
#elif defined(INFERLOOP_USE_DCU_BACKEND) && INFERLOOP_USE_DCU_BACKEND
    #include "ifl_cuda_engine.h"
    using CIflActiveLlmBackend = CIflDcuInferEngine;
#else
    // Default: self-developed engine in stub/mock mode.
    // No GPU → HwOps::DeviceMemInfo returns false → mock timing path.
    // No extra dependencies required for compilation.
    #include "ifl_cuda_engine.h"
    using CIflActiveLlmBackend = CIflCudaInferEngine;
#endif
