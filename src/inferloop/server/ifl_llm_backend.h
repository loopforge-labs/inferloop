// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstdint>
#include <memory>
#include <string>

enum class EIflLlmBatchKind : std::uint8_t
{
    Prefill = 0,
    Decode = 1,
};

struct CIflLlmBatchToken
{
    std::int32_t token{0};
    std::int32_t pos{0};
    std::int32_t seqId{0};
    bool requestLogits{false};
};

struct CIflLlmBackendConfig
{
    std::string backend{"llama"};
    std::string modelPath{};
    std::int32_t deviceId{-1};
    std::uint64_t kvBytesPerToken{0};
    std::uint64_t kvSafetyMarginMb{0};
    std::uint32_t nCtx{0};
    std::uint32_t nBatch{0};
    std::uint32_t nUBatch{0};
    std::int32_t nThreads{0};
    std::int32_t nThreadsBatch{0};
    bool flashAttn{true};
    bool offloadKqv{true};
    std::uint32_t maxSequences{0};
    std::int32_t nGpuLayers{0};
    std::uint32_t defaultTokenCapacity{0};
    std::uint32_t fallbackMaxSeqSlots{0};
    std::uint32_t minTokensPerSeq{0};

    // ---------------------------------------------------------------------------
    // Self-developed engine (CIflInferEngine<HwOps>) config.
    // Architecture fields (numLayers, numKvHeads, headDim, vocabSize) are
    // populated from the GGUF header at load time and normally left zero here.
    // They are only needed as manual overrides when running without a model file.
    // ---------------------------------------------------------------------------
    std::uint32_t engineMaxTokens{0};     // max context length override (0 = use GGUF)
    std::int32_t  eogToken{-1};           // end-of-generation token id
    std::uint32_t numLayers{0};           // model arch override (0 = from GGUF)
    std::uint32_t numKvHeads{0};          // KV head count override (0 = from GGUF)
    std::uint32_t headDim{0};             // attention head dim override (0 = from GGUF)
    std::uint32_t vocabSize{0};           // vocabulary size override (0 = from GGUF)
    std::uint32_t kvBlockSize{64};        // PagedAttention block size in tokens
    std::uint32_t kvElemBytes{2};         // KV element size: 2=fp16, 1=fp8
};

// ---------------------------------------------------------------------------
// CRTP base: zero-overhead static dispatch for hot-path methods.
//
// Concrete implementations (all from ifl_cuda_engine.h — one template, three
// HwOps policy specialisations; no llama.cpp / TRT-LLM L3 wrapper remains):
//   CIflInferEngine<CudaOps>    — self-developed CUDA engine   (NVIDIA)
//   CIflInferEngine<AscendOps>  — Huawei Ascend/CANN engine    (昇腾)
//   CIflInferEngine<DcuOps>     — Hygon DCU engine             (海光)
//
// Hot-path methods forward via static_cast<Derived*>(this)->XxxImpl(),
// resolved at compile time — no vtable, no indirect branch, fully inlinable.
// Cold-path methods (Init/Shutdown/Name/TokenCapacity) are called directly
// on the concrete type and have no overhead concern.
// ---------------------------------------------------------------------------
template <typename Derived>
class CIflLlmBackendBase
{
public:
    // ---- Hot path: static dispatch via CRTP ----

    [[nodiscard]] bool HasModel() const noexcept
    {
        return static_cast<const Derived*>(this)->HasModelImpl();
    }

    [[nodiscard]] std::uint32_t BatchLimit() const noexcept
    {
        return static_cast<const Derived*>(this)->BatchLimitImpl();
    }

    [[nodiscard]] std::uint32_t UBatchLimit() const noexcept
    {
        return static_cast<const Derived*>(this)->UBatchLimitImpl();
    }

    [[nodiscard]] bool IsEogToken(std::int32_t token) const noexcept
    {
        return static_cast<const Derived*>(this)->IsEogTokenImpl(token);
    }

    std::int32_t RunBatch(EIflLlmBatchKind kind,
        const CIflLlmBatchToken* tokens, std::int32_t tokenCount) noexcept
    {
        return static_cast<Derived*>(this)->RunBatchImpl(kind, tokens, tokenCount);
    }

    [[nodiscard]] const float* GetLogits(std::int32_t index) const noexcept
    {
        return static_cast<const Derived*>(this)->GetLogitsImpl(index);
    }

    [[nodiscard]] bool HasSampledTokens() const noexcept
    {
        return static_cast<const Derived*>(this)->HasSampledTokensImpl();
    }

    [[nodiscard]] std::int32_t GetSampledToken(std::int32_t index) const noexcept
    {
        return static_cast<const Derived*>(this)->GetSampledTokenImpl(index);
    }

    void RemoveSequence(std::int32_t seqId) noexcept
    {
        static_cast<Derived*>(this)->RemoveSequenceImpl(seqId);
    }

    // ---- Cold path: called directly on concrete type ----
    // Init, Shutdown, Name, TokenCapacity, MaxSequences, VocabSize,
    // DeviceFreeBytes, DeviceTotalBytes — defined in each backend,
    // no need for CRTP dispatch since they're only called at startup
    // or in non-performance-critical reporting paths.

protected:
    ~CIflLlmBackendBase() = default;
};

// ---------------------------------------------------------------------------
// Compile-time backend selection lives in ifl_active_backend.h
// to avoid circular includes (concrete backends include this header).
// ---------------------------------------------------------------------------
