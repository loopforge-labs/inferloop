// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// =============================================================================
// hw_ops.h — Hardware operations policy classes (compile-time dispatch).
//
// Methods are declared inline.  Stub implementations (return false / nullptr)
// are active when the hardware SDK is not present or the backend option is OFF.
// Real implementations are provided inside ifl_cuda_engine.cpp via the
// appropriate #ifdef guards.
// =============================================================================

#include <cstddef>
#include <cstdint>
#include <new>

#ifdef INFERLOOP_HAS_CUDA_RUNTIME
#include <cuda_runtime.h>
#include <cuda_fp16.h>
#include <cublas_v2.h>
#endif

// ─────────────────────────────────────────────────────────────────────────────
// Shared inline no-op stubs used by all three backends in mock mode.
// ─────────────────────────────────────────────────────────────────────────────
#define IFL_HWOPS_STUB_BOOL(...)  { return false; }
#define IFL_HWOPS_STUB_PTR(...)   { return nullptr; }
#define IFL_HWOPS_STUB_VOID(...)  {}

// ─────────────────────────────────────────────────────────────────────────────
// CUDA backend
// ─────────────────────────────────────────────────────────────────────────────

struct CudaOps
{
    static constexpr const char* kName = "cuda";

    static inline bool DeviceMemInfo([[maybe_unused]] int deviceId,
                                      [[maybe_unused]] uint64_t& freeBytes,
                                      [[maybe_unused]] uint64_t& totalBytes) noexcept
    {
#ifdef INFERLOOP_HAS_CUDA_RUNTIME
        size_t free{}, total{};
        if (cudaSetDevice(deviceId) != cudaSuccess) return false;
        if (cudaMemGetInfo(&free, &total) != cudaSuccess) return false;
        freeBytes = static_cast<uint64_t>(free);
        totalBytes = static_cast<uint64_t>(total);
        return true;
#else
        return false;
#endif
    }

    static inline void* DeviceMalloc([[maybe_unused]] size_t bytes) noexcept
    {
#ifdef INFERLOOP_HAS_CUDA_RUNTIME
        void* p = nullptr;
        cudaMalloc(&p, bytes);
        return p;
#else
        return nullptr;
#endif
    }
    static inline void  DeviceFree([[maybe_unused]] void* ptr) noexcept
    {
#ifdef INFERLOOP_HAS_CUDA_RUNTIME
        cudaFree(ptr);
#endif
    }
    static inline void  MemsetDevice([[maybe_unused]] void* dst, [[maybe_unused]] int val,
                                      [[maybe_unused]] size_t bytes,
                                      [[maybe_unused]] void* stream) noexcept
    {
#ifdef INFERLOOP_HAS_CUDA_RUNTIME
        cudaMemsetAsync(dst, val, bytes, static_cast<cudaStream_t>(stream));
#endif
    }
    static inline void  MemcpyH2D([[maybe_unused]] void* dst, [[maybe_unused]] const void* src,
                                    [[maybe_unused]] size_t bytes,
                                    [[maybe_unused]] void* stream) noexcept
    {
#ifdef INFERLOOP_HAS_CUDA_RUNTIME
        cudaMemcpyAsync(dst, src, bytes, cudaMemcpyHostToDevice, static_cast<cudaStream_t>(stream));
#endif
    }
    static inline void  MemcpyD2H([[maybe_unused]] void* dst, [[maybe_unused]] const void* src,
                                    [[maybe_unused]] size_t bytes,
                                    [[maybe_unused]] void* stream) noexcept
    {
#ifdef INFERLOOP_HAS_CUDA_RUNTIME
        cudaMemcpyAsync(dst, src, bytes, cudaMemcpyDeviceToHost, static_cast<cudaStream_t>(stream));
#endif
    }
    static inline void* CreateStream() noexcept
    {
#ifdef INFERLOOP_HAS_CUDA_RUNTIME
        cudaStream_t s = nullptr;
        cudaStreamCreate(&s);
        return s;
#else
        return nullptr;
#endif
    }
    static inline void  DestroyStream([[maybe_unused]] void* stream) noexcept
    {
#ifdef INFERLOOP_HAS_CUDA_RUNTIME
        cudaStreamDestroy(static_cast<cudaStream_t>(stream));
#endif
    }
    static inline void  SyncStream([[maybe_unused]] void* stream) noexcept
    {
#ifdef INFERLOOP_HAS_CUDA_RUNTIME
        cudaStreamSynchronize(static_cast<cudaStream_t>(stream));
#endif
    }

    static inline void* CreateGemmHandle([[maybe_unused]] void* stream) noexcept
        IFL_HWOPS_STUB_PTR(stream)
    static inline void  DestroyGemmHandle([[maybe_unused]] void* handle) noexcept
        IFL_HWOPS_STUB_VOID(handle)

    static inline bool GemmFp16([[maybe_unused]] void* handle,
                                  [[maybe_unused]] int M, [[maybe_unused]] int N,
                                  [[maybe_unused]] int K,
                                  [[maybe_unused]] const void* A,
                                  [[maybe_unused]] const void* B,
                                  [[maybe_unused]] void* C,
                                  [[maybe_unused]] void* stream) noexcept
        IFL_HWOPS_STUB_BOOL(handle, M, N, K, A, B, C, stream)

    static inline bool RmsNorm([[maybe_unused]] void* out,
                                 [[maybe_unused]] const void* x,
                                 [[maybe_unused]] const void* gamma,
                                 [[maybe_unused]] float eps,
                                 [[maybe_unused]] int batchSize,
                                 [[maybe_unused]] int hiddenDim,
                                 [[maybe_unused]] void* stream) noexcept
        IFL_HWOPS_STUB_BOOL(out, x, gamma, eps, batchSize, hiddenDim, stream)

    static inline bool Gather([[maybe_unused]] const void* table,
                                [[maybe_unused]] const int32_t* ids,
                                [[maybe_unused]] void* out,
                                [[maybe_unused]] int batchSize,
                                [[maybe_unused]] int hiddenDim,
                                [[maybe_unused]] void* stream) noexcept
        IFL_HWOPS_STUB_BOOL(table, ids, out, batchSize, hiddenDim, stream)

    static inline bool PrefillPagedAttn([[maybe_unused]] void* handler,
                                         [[maybe_unused]] const void* q,
                                         [[maybe_unused]] const void* kv_data,
                                         [[maybe_unused]] const int32_t* q_indptr,
                                         [[maybe_unused]] const int32_t* kv_indptr,
                                         [[maybe_unused]] const int32_t* kv_indices,
                                         [[maybe_unused]] const int32_t* kv_last_page_len,
                                         [[maybe_unused]] void* attn_out,
                                         [[maybe_unused]] int numSeqs,
                                         [[maybe_unused]] int numQHeads,
                                         [[maybe_unused]] int numKvHeads,
                                         [[maybe_unused]] int headDim,
                                         [[maybe_unused]] int pageSize,
                                         [[maybe_unused]] float smScale,
                                         [[maybe_unused]] float ropeTheta,
                                         [[maybe_unused]] void* stream) noexcept
        IFL_HWOPS_STUB_BOOL(handler, q, kv_data, q_indptr, kv_indptr, kv_indices,
                             kv_last_page_len, attn_out, numSeqs, numQHeads, numKvHeads,
                             headDim, pageSize, smScale, ropeTheta, stream)

    static inline bool DecodePagedAttn([[maybe_unused]] void* handler,
                                        [[maybe_unused]] const void* q,
                                        [[maybe_unused]] const void* kv_data,
                                        [[maybe_unused]] const int32_t* kv_indptr,
                                        [[maybe_unused]] const int32_t* kv_indices,
                                        [[maybe_unused]] const int32_t* kv_last_page_len,
                                        [[maybe_unused]] void* attn_out,
                                        [[maybe_unused]] int numSeqs,
                                        [[maybe_unused]] int numQHeads,
                                        [[maybe_unused]] int numKvHeads,
                                        [[maybe_unused]] int headDim,
                                        [[maybe_unused]] int pageSize,
                                        [[maybe_unused]] float smScale,
                                        [[maybe_unused]] float ropeTheta,
                                        [[maybe_unused]] void* stream) noexcept
        IFL_HWOPS_STUB_BOOL(handler, q, kv_data, kv_indptr, kv_indices,
                             kv_last_page_len, attn_out, numSeqs, numQHeads, numKvHeads,
                             headDim, pageSize, smScale, ropeTheta, stream)

    static inline bool AddInPlace([[maybe_unused]] void* a,
                                   [[maybe_unused]] const void* b,
                                   [[maybe_unused]] int n,
                                   [[maybe_unused]] void* stream) noexcept
        IFL_HWOPS_STUB_BOOL(a, b, n, stream)

    static inline bool SwiGLU([[maybe_unused]] void* gate_out,
                                [[maybe_unused]] const void* gate,
                                [[maybe_unused]] const void* up,
                                [[maybe_unused]] int batchSize,
                                [[maybe_unused]] int ffnDim,
                                [[maybe_unused]] void* stream) noexcept
        IFL_HWOPS_STUB_BOOL(gate_out, gate, up, batchSize, ffnDim, stream)

    static inline void* CreatePrefillHandler() noexcept { return nullptr; }
    static inline void  DestroyPrefillHandler([[maybe_unused]] void* h) noexcept {}
    static inline void* CreateDecodeHandler() noexcept  { return nullptr; }
    static inline void  DestroyDecodeHandler([[maybe_unused]] void* h) noexcept {}

    static inline void* HostPinnedAlloc([[maybe_unused]] size_t bytes) noexcept
    {
#ifdef INFERLOOP_HAS_CUDA_RUNTIME
        void* p = nullptr;
        cudaHostAlloc(&p, bytes, cudaHostAllocDefault);
        return p;
#else
        return ::operator new(bytes, std::nothrow);
#endif
    }
    static inline void  HostPinnedFree([[maybe_unused]] void* ptr) noexcept
    {
#ifdef INFERLOOP_HAS_CUDA_RUNTIME
        cudaFreeHost(ptr);
#else
        ::operator delete(ptr);
#endif
    }
};

// ─────────────────────────────────────────────────────────────────────────────
// Ascend backend — stub (real impl added when INFERLOOP_HAS_ASCEND_RUNTIME)
// ─────────────────────────────────────────────────────────────────────────────

struct AscendOps
{
    static constexpr const char* kName = "ascend";

    static inline bool DeviceMemInfo([[maybe_unused]] int d,
                                      [[maybe_unused]] uint64_t& f,
                                      [[maybe_unused]] uint64_t& t) noexcept { return false; }
    static inline void* DeviceMalloc([[maybe_unused]] size_t b) noexcept     { return nullptr; }
    static inline void  DeviceFree([[maybe_unused]] void* p) noexcept        {}
    static inline void  MemsetDevice([[maybe_unused]] void* d, [[maybe_unused]] int v,
                                      [[maybe_unused]] size_t b,
                                      [[maybe_unused]] void* s) noexcept     {}
    static inline void  MemcpyH2D([[maybe_unused]] void* d, [[maybe_unused]] const void* s,
                                    [[maybe_unused]] size_t b,
                                    [[maybe_unused]] void* st) noexcept      {}
    static inline void  MemcpyD2H([[maybe_unused]] void* d, [[maybe_unused]] const void* s,
                                    [[maybe_unused]] size_t b,
                                    [[maybe_unused]] void* st) noexcept      {}
    static inline void* CreateStream() noexcept                              { return nullptr; }
    static inline void  DestroyStream([[maybe_unused]] void* s) noexcept     {}
    static inline void  SyncStream([[maybe_unused]] void* s) noexcept        {}
    static inline void* CreateGemmHandle([[maybe_unused]] void* s) noexcept  { return nullptr; }
    static inline void  DestroyGemmHandle([[maybe_unused]] void* h) noexcept {}

    static inline bool GemmFp16([[maybe_unused]] void* h,
                                  [[maybe_unused]] int M, [[maybe_unused]] int N,
                                  [[maybe_unused]] int K,
                                  [[maybe_unused]] const void* A,
                                  [[maybe_unused]] const void* B,
                                  [[maybe_unused]] void* C,
                                  [[maybe_unused]] void* s) noexcept         { return false; }
    static inline bool RmsNorm([[maybe_unused]] void* o, [[maybe_unused]] const void* x,
                                 [[maybe_unused]] const void* g,
                                 [[maybe_unused]] float e, [[maybe_unused]] int b,
                                 [[maybe_unused]] int h, [[maybe_unused]] void* s) noexcept
                                                                               { return false; }
    static inline bool Gather([[maybe_unused]] const void* t,
                                [[maybe_unused]] const int32_t* ids,
                                [[maybe_unused]] void* o, [[maybe_unused]] int b,
                                [[maybe_unused]] int h,
                                [[maybe_unused]] void* s) noexcept            { return false; }
    static inline bool PrefillPagedAttn([[maybe_unused]] void* h,
                                         [[maybe_unused]] const void* q,
                                         [[maybe_unused]] const void* kv,
                                         [[maybe_unused]] const int32_t* qi,
                                         [[maybe_unused]] const int32_t* kvi,
                                         [[maybe_unused]] const int32_t* kvidx,
                                         [[maybe_unused]] const int32_t* kvlp,
                                         [[maybe_unused]] void* ao,
                                         [[maybe_unused]] int ns,
                                         [[maybe_unused]] int nq, [[maybe_unused]] int nk,
                                         [[maybe_unused]] int hd, [[maybe_unused]] int ps,
                                         [[maybe_unused]] float sm, [[maybe_unused]] float rt,
                                         [[maybe_unused]] void* s) noexcept   { return false; }
    static inline bool DecodePagedAttn([[maybe_unused]] void* h,
                                        [[maybe_unused]] const void* q,
                                        [[maybe_unused]] const void* kv,
                                        [[maybe_unused]] const int32_t* kvi,
                                        [[maybe_unused]] const int32_t* kvidx,
                                        [[maybe_unused]] const int32_t* kvlp,
                                        [[maybe_unused]] void* ao,
                                        [[maybe_unused]] int ns,
                                        [[maybe_unused]] int nq, [[maybe_unused]] int nk,
                                        [[maybe_unused]] int hd, [[maybe_unused]] int ps,
                                        [[maybe_unused]] float sm, [[maybe_unused]] float rt,
                                        [[maybe_unused]] void* s) noexcept    { return false; }
    static inline bool AddInPlace([[maybe_unused]] void* a, [[maybe_unused]] const void* b,
                                   [[maybe_unused]] int n,
                                   [[maybe_unused]] void* s) noexcept         { return false; }
    static inline bool SwiGLU([[maybe_unused]] void* go, [[maybe_unused]] const void* g,
                                [[maybe_unused]] const void* u,
                                [[maybe_unused]] int b, [[maybe_unused]] int f,
                                [[maybe_unused]] void* s) noexcept            { return false; }

    static inline void* CreatePrefillHandler() noexcept                       { return nullptr; }
    static inline void  DestroyPrefillHandler([[maybe_unused]] void* h) noexcept {}
    static inline void* CreateDecodeHandler() noexcept                        { return nullptr; }
    static inline void  DestroyDecodeHandler([[maybe_unused]] void* h) noexcept {}
    static inline void* HostPinnedAlloc([[maybe_unused]] size_t b) noexcept
        { return ::operator new(b, std::nothrow); }
    static inline void  HostPinnedFree([[maybe_unused]] void* p) noexcept
        { ::operator delete(p); }
};

// ─────────────────────────────────────────────────────────────────────────────
// Hygon DCU backend — stub (real impl added when INFERLOOP_USE_DCU_BACKEND)
// ─────────────────────────────────────────────────────────────────────────────

struct DcuOps
{
    static constexpr const char* kName = "dcu";

    static inline bool DeviceMemInfo([[maybe_unused]] int d,
                                      [[maybe_unused]] uint64_t& f,
                                      [[maybe_unused]] uint64_t& t) noexcept { return false; }
    static inline void* DeviceMalloc([[maybe_unused]] size_t b) noexcept     { return nullptr; }
    static inline void  DeviceFree([[maybe_unused]] void* p) noexcept        {}
    static inline void  MemsetDevice([[maybe_unused]] void* d, [[maybe_unused]] int v,
                                      [[maybe_unused]] size_t b,
                                      [[maybe_unused]] void* s) noexcept     {}
    static inline void  MemcpyH2D([[maybe_unused]] void* d, [[maybe_unused]] const void* s,
                                    [[maybe_unused]] size_t b,
                                    [[maybe_unused]] void* st) noexcept      {}
    static inline void  MemcpyD2H([[maybe_unused]] void* d, [[maybe_unused]] const void* s,
                                    [[maybe_unused]] size_t b,
                                    [[maybe_unused]] void* st) noexcept      {}
    static inline void* CreateStream() noexcept                              { return nullptr; }
    static inline void  DestroyStream([[maybe_unused]] void* s) noexcept     {}
    static inline void  SyncStream([[maybe_unused]] void* s) noexcept        {}
    static inline void* CreateGemmHandle([[maybe_unused]] void* s) noexcept  { return nullptr; }
    static inline void  DestroyGemmHandle([[maybe_unused]] void* h) noexcept {}

    static inline bool GemmFp16([[maybe_unused]] void* h,
                                  [[maybe_unused]] int M, [[maybe_unused]] int N,
                                  [[maybe_unused]] int K,
                                  [[maybe_unused]] const void* A,
                                  [[maybe_unused]] const void* B,
                                  [[maybe_unused]] void* C,
                                  [[maybe_unused]] void* s) noexcept         { return false; }
    static inline bool RmsNorm([[maybe_unused]] void* o, [[maybe_unused]] const void* x,
                                 [[maybe_unused]] const void* g,
                                 [[maybe_unused]] float e, [[maybe_unused]] int b,
                                 [[maybe_unused]] int h, [[maybe_unused]] void* s) noexcept
                                                                               { return false; }
    static inline bool Gather([[maybe_unused]] const void* t,
                                [[maybe_unused]] const int32_t* ids,
                                [[maybe_unused]] void* o, [[maybe_unused]] int b,
                                [[maybe_unused]] int h,
                                [[maybe_unused]] void* s) noexcept            { return false; }
    static inline bool PrefillPagedAttn([[maybe_unused]] void* h,
                                         [[maybe_unused]] const void* q,
                                         [[maybe_unused]] const void* kv,
                                         [[maybe_unused]] const int32_t* qi,
                                         [[maybe_unused]] const int32_t* kvi,
                                         [[maybe_unused]] const int32_t* kvidx,
                                         [[maybe_unused]] const int32_t* kvlp,
                                         [[maybe_unused]] void* ao,
                                         [[maybe_unused]] int ns,
                                         [[maybe_unused]] int nq, [[maybe_unused]] int nk,
                                         [[maybe_unused]] int hd, [[maybe_unused]] int ps,
                                         [[maybe_unused]] float sm, [[maybe_unused]] float rt,
                                         [[maybe_unused]] void* s) noexcept   { return false; }
    static inline bool DecodePagedAttn([[maybe_unused]] void* h,
                                        [[maybe_unused]] const void* q,
                                        [[maybe_unused]] const void* kv,
                                        [[maybe_unused]] const int32_t* kvi,
                                        [[maybe_unused]] const int32_t* kvidx,
                                        [[maybe_unused]] const int32_t* kvlp,
                                        [[maybe_unused]] void* ao,
                                        [[maybe_unused]] int ns,
                                        [[maybe_unused]] int nq, [[maybe_unused]] int nk,
                                        [[maybe_unused]] int hd, [[maybe_unused]] int ps,
                                        [[maybe_unused]] float sm, [[maybe_unused]] float rt,
                                        [[maybe_unused]] void* s) noexcept    { return false; }
    static inline bool AddInPlace([[maybe_unused]] void* a, [[maybe_unused]] const void* b,
                                   [[maybe_unused]] int n,
                                   [[maybe_unused]] void* s) noexcept         { return false; }
    static inline bool SwiGLU([[maybe_unused]] void* go, [[maybe_unused]] const void* g,
                                [[maybe_unused]] const void* u,
                                [[maybe_unused]] int b, [[maybe_unused]] int f,
                                [[maybe_unused]] void* s) noexcept            { return false; }

    static inline void* CreatePrefillHandler() noexcept                       { return nullptr; }
    static inline void  DestroyPrefillHandler([[maybe_unused]] void* h) noexcept {}
    static inline void* CreateDecodeHandler() noexcept                        { return nullptr; }
    static inline void  DestroyDecodeHandler([[maybe_unused]] void* h) noexcept {}
    static inline void* HostPinnedAlloc([[maybe_unused]] size_t b) noexcept
        { return ::operator new(b, std::nothrow); }
    static inline void  HostPinnedFree([[maybe_unused]] void* p) noexcept
        { ::operator delete(p); }
};

#undef IFL_HWOPS_STUB_BOOL
#undef IFL_HWOPS_STUB_PTR
#undef IFL_HWOPS_STUB_VOID
