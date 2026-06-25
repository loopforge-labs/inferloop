// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/configure/configure.h"
#include "runtime_core/os/os_time.h"

#include "ifl_infer_scheduler.h"

#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fmt/format.h>
#include <memory>
#include <utility>

#include "runtime_core/log.h"

namespace
{
    class CInferSchedulerCfg
    {
    public:
        CFG_BIND_ATTR(model_path, backend, kv_bytes_per_token, kv_safety_margin_mb,
                      n_ctx, n_batch, n_ubatch, n_threads, n_threads_batch,
                      flash_attn, offload_kqv,
                      engine_max_tokens, vocab_size, eog_token,
                      num_layers, num_kv_heads, head_dim,
                      kv_block_size, kv_elem_bytes,
                      max_sequences, max_cached_jobs, n_gpu_layers)
        runtime::RuntimeString model_path{};
        runtime::RuntimeString backend{};
        std::uint64_t kv_bytes_per_token{CIflInferScheduler::DEFAULT_KV_BYTES_PER_TOKEN};
        std::uint64_t kv_safety_margin_mb{512};
        std::uint32_t n_ctx{0};
        std::uint32_t n_batch{4096};
        std::uint32_t n_ubatch{512};
        std::int32_t n_threads{0};
        std::int32_t n_threads_batch{0};
        std::int32_t flash_attn{1};
        std::int32_t offload_kqv{1};
        std::uint32_t engine_max_tokens{0};
        std::uint32_t vocab_size{32000};
        std::int32_t eog_token{2};
        std::uint32_t num_layers{0};
        std::uint32_t num_kv_heads{0};
        std::uint32_t head_dim{0};
        std::uint32_t kv_block_size{64};
        std::uint32_t kv_elem_bytes{2};
        std::uint32_t max_sequences{0};
        std::uint32_t max_cached_jobs{0};
        std::int32_t n_gpu_layers{99};
    };

    constexpr std::uint64_t K_MIN_STATS_REPORT_US = 250'000ULL;
    constexpr std::uint64_t K_MOCK_PREFILL_US_PER_TOKEN = 10ULL;
    constexpr std::uint64_t K_MOCK_DECODE_US_PER_TOKEN = 5ULL;

    [[nodiscard]] bool IsTruthyEnv(const char* value) noexcept
    {
        if (value == nullptr)
        {
            return false;
        }

        return std::strcmp(value, "1") == 0
            || std::strcmp(value, "true") == 0
            || std::strcmp(value, "TRUE") == 0
            || std::strcmp(value, "yes") == 0
            || std::strcmp(value, "YES") == 0
            || std::strcmp(value, "on") == 0
            || std::strcmp(value, "ON") == 0;
    }

    template <typename... Args>
    void SafeTracePrint(FILE* stream,
                        fmt::format_string<Args...> format,
                        Args&&... args) noexcept
    {
        try
        {
            fmt::print(stream, format, std::forward<Args>(args)...);
            std::fflush(stream);
        }
        catch (...)
        {
        }
    }

    std::int32_t GreedyArgmax(const float* logits, const int n) noexcept
    {
        std::int32_t best = 0;
        float bestVal = logits[0];
        for (int i = 1; i < n; ++i)
        {
            if (logits[i] > bestVal)
            {
                bestVal = logits[i];
                best = i;
            }
        }
        return best;
    }

    std::int32_t MakeSyntheticPromptToken(const std::uint32_t promptCursor,
                                          const int nVocab) noexcept
    {
        if (nVocab <= 1)
        {
            return static_cast<std::int32_t>((promptCursor % 1024U) + 1U);
        }

        return static_cast<std::int32_t>(
            (promptCursor + 1U) % static_cast<std::uint32_t>(nVocab));
    }

    std::int32_t MakeSyntheticGeneratedToken(const std::uint64_t requestId,
                                             const std::uint32_t generatedTokens,
                                             const int nVocab) noexcept
    {
        if (nVocab <= 1)
        {
            return static_cast<std::int32_t>((requestId + generatedTokens) % 1024ULL) + 1;
        }

        const auto span = static_cast<std::uint64_t>(nVocab - 1);
        return static_cast<std::int32_t>(((requestId + generatedTokens) % span) + 1ULL);
    }
} // namespace

CIflInferScheduler::CIflInferScheduler()
    : m_reportTimer(*this)
{
}

typename runtime::ServiceReactor::ChannelHandler*
CIflInferScheduler::AllocateChannelServiceHandler() noexcept
{
    return new (std::nothrow) runtime::ServiceReactor::ChannelServiceHandler<CIflInferScheduler>(
        this->getChannelHandler(),
        *this,
        *this);
}

void CIflInferScheduler::getSubMsgTypeList(std::list<std::uint16_t>& msgTypeList) noexcept
{
    msgTypeList.push_back(INFERLOOP::CGpuSubmitMsg::MSG_TYPE);
}

void CIflInferScheduler::processMessage(runtime::Message* message) noexcept
{
    if (message == nullptr)
    {
        return;
    }

    switch (message->getMsgType())
    {
        case INFERLOOP::CGpuSubmitMsg::MSG_TYPE:
        {
            INFERLOOP::CGpuSubmitMsg decodedMsg;
            if (runtime::decodeMessage(decodedMsg, message) == 0)
            {
                OnGpuSubmitMsg(decodedMsg);
                RunContinuousBatchIfIdle(false);
            }
            else
            {
                RUNTIME_CORE_RUN_WARNING_LOG("[infer-sched] failed to decode gpu submit message");
            }
            break;
        }
        default:
        {
            runtime::ServiceReactor::processMessage(message);
            break;
        }
    }
}

void CIflInferScheduler::TraceBatchFunction(
    const char* event,
    const char* func,
    const std::uint64_t roundId) const noexcept
{
    if (!m_batchTraceEnabled)
    {
        return;
    }

    std::uint32_t pendingPrefillSlots = 0;
    std::uint32_t decodeReadySlots = 0;
    for (const auto& slot : m_slots)
    {
        if (slot.NeedsPrefill())
        {
            ++pendingPrefillSlots;
        }
        if (slot.IsDecodeReady())
        {
            ++decodeReadySlots;
        }
    }

    SafeTracePrint(stderr,
                   "[infer-trace] t_us={} round={} {} {} staged={} cached={} active={} "
                   "prefillReady={} decodeReady={} kv={}/{} submitted={} completed={}\n",
                   runtime::socket::SteadyClockUs(),
                   roundId,
                   event,
                   func,
                   m_stagedJobs.size(),
                   m_cachedJobs.size(),
                   m_activeCount,
                   pendingPrefillSlots,
                   decodeReadySlots,
                   m_kvTokensUsed,
                   m_tokenCapacity,
                   m_submitted,
                   m_completed);
}

// ---- OnInit: vLLM-style hardware-aware initialization ----
//
// Phase 1: Detect hardware (GPU model, VRAM).
// Phase 2: Compute n_ctx from actual free VRAM -- one-shot GPU grab.
// Phase 3: Derive m_maxSeqSlots from n_ctx (tokenCapacity / MIN_TOKENS_PER_SEQ).
//          Each sequence needs at least MIN_TOKENS_PER_SEQ tokens to make progress,
//          so this is the physical upper bound on concurrency.
// Phase 4: Derive server-side waiting-queue capacity proportional to m_maxSeqSlots.
// Config values override if explicitly set (> 0); otherwise hardware wins.

std::int32_t CIflInferScheduler::OnInit() noexcept
{
    this->setAffinity();
    if (runtime::ServiceReactor::OnInit() != 0)
    {
        return -1;
    }

    CInferSchedulerCfg cfg;
    (void)runtime::Config::getProfileNode("inferloop", cfg);
    m_modelPath = cfg.model_path.c_str();
    const bool hasConfiguredModelPath = !m_modelPath.empty();
    const bool modelFileExists =
        hasConfiguredModelPath && std::filesystem::exists(std::filesystem::path(m_modelPath));
    if (hasConfiguredModelPath && !modelFileExists)
    {
        RUNTIME_CORE_RUN_WARNING_LOG("[infer-sched] configured model_path does not exist: {}",
                                     m_modelPath);
    }
    if (cfg.kv_bytes_per_token > 0)
    {
        m_kvBytesPerToken = cfg.kv_bytes_per_token;
    }

    m_boundDeviceId = static_cast<std::int32_t>(this->getTaskID()) - 1;
    m_batchTraceEnabled = IsTruthyEnv(std::getenv("INFERLOOP_BATCH_TRACE"));
    if (m_batchTraceEnabled)
    {
        SafeTracePrint(stderr,
                       "[infer-trace] enabled taskId={} deviceId={} model={}\n",
                       this->getTaskID(),
                       m_boundDeviceId,
                       m_modelPath);
    }

    // Phase 1: hardware detection is delegated to the backend.
    // Each HwOps policy (CudaOps/AscendOps/DcuOps) implements DeviceMemInfo via
    // its native runtime (cudaMemGetInfo / aclrtGetMemInfo / hipMemGetInfo), so
    // the scheduler stays hardware-agnostic.  Device free/total bytes are read
    // back from the backend right after Init() below.

    m_llmBackend = std::make_unique<CIflActiveLlmBackend>();
    if (m_llmBackend == nullptr)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[infer-sched] failed to create backend");
        return -1;
    }
    RUNTIME_CORE_RUN_INFO_LOG("[infer-sched] backend: {} (compiled-in)", m_llmBackend->Name());

    CIflLlmBackendConfig backendCfg;
    backendCfg.backend = m_llmBackend->Name();
    backendCfg.modelPath = m_modelPath;
    backendCfg.deviceId = m_boundDeviceId;
    backendCfg.kvBytesPerToken = m_kvBytesPerToken;
    backendCfg.kvSafetyMarginMb = cfg.kv_safety_margin_mb;
    backendCfg.nCtx = cfg.n_ctx;
    backendCfg.nBatch = cfg.n_batch;
    backendCfg.nUBatch = cfg.n_ubatch;
    backendCfg.nThreads = cfg.n_threads;
    backendCfg.nThreadsBatch = cfg.n_threads_batch;
    backendCfg.flashAttn = (cfg.flash_attn != 0);
    backendCfg.offloadKqv = (cfg.offload_kqv != 0);
    backendCfg.maxSequences = cfg.max_sequences;
    backendCfg.nGpuLayers = cfg.n_gpu_layers;
    backendCfg.defaultTokenCapacity = DEFAULT_TOKEN_CAPACITY;
    backendCfg.fallbackMaxSeqSlots = FALLBACK_MAX_SEQ_SLOTS;
    backendCfg.minTokensPerSeq = MIN_TOKENS_PER_SEQ;
    backendCfg.engineMaxTokens = cfg.engine_max_tokens;
    backendCfg.vocabSize       = cfg.vocab_size;
    backendCfg.eogToken        = cfg.eog_token;
    backendCfg.numLayers       = cfg.num_layers;
    backendCfg.numKvHeads      = cfg.num_kv_heads;
    backendCfg.headDim         = cfg.head_dim;
    backendCfg.kvBlockSize     = cfg.kv_block_size;
    backendCfg.kvElemBytes     = cfg.kv_elem_bytes;

    if (m_llmBackend->Init(backendCfg) != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[infer-sched] backend init failed: backend={}, model={}",
                          m_llmBackend->Name(),
                          m_modelPath);
        m_llmBackend.reset();
        return -1;
    }

    if (m_llmBackend->DeviceFreeBytes() > 0U)
    {
        m_deviceFreeBytes = m_llmBackend->DeviceFreeBytes();
    }
    if (m_llmBackend->DeviceTotalBytes() > 0U)
    {
        m_deviceTotalBytes = m_llmBackend->DeviceTotalBytes();
    }
    if (m_llmBackend->TokenCapacity() > 0U)
    {
        m_tokenCapacity = m_llmBackend->TokenCapacity();
    }

    if (cfg.max_sequences > 0U)
    {
        m_maxSeqSlots = cfg.max_sequences;
    }
    else if (m_llmBackend->MaxSequences() > 0U)
    {
        m_maxSeqSlots = m_llmBackend->MaxSequences();
    }
    else
    {
        m_maxSeqSlots = m_tokenCapacity / MIN_TOKENS_PER_SEQ;
        if (m_maxSeqSlots == 0U)
        {
            m_maxSeqSlots = FALLBACK_MAX_SEQ_SLOTS;
        }
    }

    m_vocabSize = m_llmBackend->VocabSize();
    if (m_llmBackend->HasModel())
    {
        const std::uint32_t batchLimit = m_llmBackend->BatchLimit();
        if (batchLimit > 0U && m_maxSeqSlots > batchLimit)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("[infer-sched] invalid runtime batch size: maxSeqSlots={} exceeds "
                              "backendBatchLimit={}",
                              m_maxSeqSlots,
                              batchLimit);
            m_llmBackend->Shutdown();
            m_llmBackend.reset();
            return -1;
        }

        RUNTIME_CORE_RUN_INFO_LOG("[infer-sched] backend={} loaded: model={}, ctx={}, batch={}, ubatch={}, "
                         "vocab={}, n_seq_max={}",
                         m_llmBackend->Name(),
                         m_modelPath,
                         m_tokenCapacity,
                         m_llmBackend->BatchLimit(),
                         m_llmBackend->UBatchLimit(),
                         m_vocabSize,
                         m_maxSeqSlots);
    }
    else
    {
        if (!hasConfiguredModelPath)
        {
            RUNTIME_CORE_RUN_WARNING_LOG("[infer-sched] backend={} initialized without model_path, mock mode",
                                         m_llmBackend->Name());
        }
        else if (!modelFileExists)
        {
            RUNTIME_CORE_RUN_WARNING_LOG("[infer-sched] backend={} skipped model load because "
                                         "model file is missing: {}",
                                         m_llmBackend->Name(),
                                         m_modelPath);
        }
        else
        {
            RUNTIME_CORE_RUN_WARNING_LOG("[infer-sched] backend={} did not activate the configured "
                                         "model because runtime hardware is unavailable; configured "
                                         "model={}",
                                         m_llmBackend->Name(),
                                         m_modelPath);
        }
    }

    // Phase 4: derive waiting-queue capacity -- proportional to concurrency capacity
    if (cfg.max_cached_jobs > 0)
    {
        m_maxCachedJobs = cfg.max_cached_jobs;
    }
    else
    {
        m_maxCachedJobs = m_maxSeqSlots;
    }

    RUNTIME_CORE_RUN_INFO_LOG("[infer-sched] hardware-derived: tokenCapacity={}, maxSeqSlots={} "
                     "(=n_ctx/{} or config), maxCachedJobs={}",
                     m_tokenCapacity, m_maxSeqSlots, MIN_TOKENS_PER_SEQ, m_maxCachedJobs);

    m_slots.resize(m_maxSeqSlots);
    m_stagedJobs.clear();
    m_cachedJobs.clear();
    m_freeSlotStack.clear();
    m_decodeActiveIdx.clear();
    m_freeSlotStack.reserve(m_maxSeqSlots);
    m_decodeActiveIdx.reserve(m_maxSeqSlots);
    InitializeSlotBookkeeping();

    (void)this->setTimer(&m_reportTimer, 1, 1);
    m_lastReportTsUs = runtime::socket::SteadyClockUs();

    RUNTIME_CORE_RUN_INFO_LOG("[infer-sched] ready, serviceId={}, deviceId={}, kvBytesPerToken={}, "
                     "tokenCapacity={}, freeMB={}, totalMB={}, maxSeqSlots={}, maxCachedJobs={}",
                     this->getTaskID(), m_boundDeviceId, m_kvBytesPerToken,
                     m_tokenCapacity,
                     m_deviceFreeBytes / (1024ULL * 1024ULL),
                     m_deviceTotalBytes / (1024ULL * 1024ULL),
                     m_maxSeqSlots, m_maxCachedJobs);
    return 0;
}

std::int32_t CIflInferScheduler::OnExit() noexcept
{
    this->CancelTimer(&m_reportTimer);

    m_stagedJobs.clear();
    m_cachedJobs.clear();
    ResetAllSlots();

    m_vocabSize = 0;
    m_lastReportTsUs = 0;
    if (m_llmBackend != nullptr)
    {
        m_llmBackend->Shutdown();
        m_llmBackend.reset();
    }

    return runtime::ServiceReactor::OnExit();
}

std::uint32_t CIflInferScheduler::GetTokenCapacity() const noexcept
{
    return m_tokenCapacity;
}

std::uint64_t CIflInferScheduler::GetKvBytesPerToken() const noexcept
{
    return m_kvBytesPerToken;
}

std::uint32_t CIflInferScheduler::GetRemainingTokens() const noexcept
{
    return (m_tokenCapacity > m_kvTokensUsed) ? (m_tokenCapacity - m_kvTokensUsed) : 0U;
}

std::int32_t CIflInferScheduler::GetBoundDeviceId() const noexcept
{
    return m_boundDeviceId;
}

std::uint64_t CIflInferScheduler::GetLastDecodeStepUs() const noexcept
{
    return m_lastDecodeStepUs;
}

std::uint32_t CIflInferScheduler::GetActiveJobCount() const noexcept
{
    return m_activeCount;
}

std::uint32_t CIflInferScheduler::GetTotalTaskCount() const noexcept
{
    return m_activeCount + QueuedJobCount();
}

std::uint32_t CIflInferScheduler::GetMaxTotalTasks() const noexcept
{
    return m_maxSeqSlots + m_maxCachedJobs;
}

std::uint32_t CIflInferScheduler::GetCachedJobCount() const noexcept
{
    return static_cast<std::uint32_t>(m_cachedJobs.size());
}

std::uint32_t CIflInferScheduler::GetMaxCachedJobs() const noexcept
{
    return m_maxCachedJobs;
}

std::uint32_t CIflInferScheduler::NormalizePromptTokens(const PendingJob& job) noexcept
{
    return (job.promptTokens > 0) ? job.promptTokens : 256U;
}

std::uint32_t CIflInferScheduler::NormalizeMaxTokens(const PendingJob& job) noexcept
{
    return (job.maxNewTokens > 0) ? job.maxNewTokens : 16U;
}

std::uint32_t CIflInferScheduler::NormalizeReservedTokens(const PendingJob& job) const noexcept
{
    const std::uint32_t promptTokens = NormalizePromptTokens(job);
    const std::uint32_t maxNewTokens = NormalizeMaxTokens(job);

    if (job.reservedTokens > 0U)
    {
        return std::max(job.reservedTokens, promptTokens);
    }

    if (job.reservedKvBytes > 0U && m_kvBytesPerToken > 0U)
    {
        const std::uint64_t reservedFromBytes =
            (job.reservedKvBytes + m_kvBytesPerToken - 1U) / m_kvBytesPerToken;
        return static_cast<std::uint32_t>(
            std::min<std::uint64_t>(
                std::numeric_limits<std::uint32_t>::max(),
                std::max<std::uint64_t>(reservedFromBytes, promptTokens)));
    }

    return promptTokens + maxNewTokens;
}

std::uint32_t CIflInferScheduler::GetKvUtilizationPct() const noexcept
{
    if (m_tokenCapacity == 0)
    {
        return 0U;
    }
    return static_cast<std::uint32_t>(
        std::min<std::uint64_t>(
            100ULL,
            (100ULL * static_cast<std::uint64_t>(m_kvTokensUsed))
                / static_cast<std::uint64_t>(m_tokenCapacity)));
}

std::uint32_t CIflInferScheduler::GetAverageCompletionPct() const noexcept
{
    std::uint64_t completionPctSum = 0;
    std::uint32_t activeSlots = 0;
    for (const auto& slot : m_slots)
    {
        if (!slot.active)
        {
            continue;
        }

        completionPctSum += slot.CompletionPct();
        ++activeSlots;
    }

    if (activeSlots == 0)
    {
        return 0U;
    }
    return static_cast<std::uint32_t>(completionPctSum / activeSlots);
}

void CIflInferScheduler::InitializeSlotBookkeeping() noexcept
{
    m_activeCount = 0;
    m_kvTokensUsed = 0;
    m_freeSlotStack.clear();
    m_decodeActiveIdx.clear();

    for (auto& slot : m_slots)
    {
        slot.Reset();
    }

    for (std::uint32_t s = m_maxSeqSlots; s > 0; --s)
    {
        m_freeSlotStack.push_back(s - 1U);
    }
}

std::uint32_t CIflInferScheduler::AcquireFreeSlot() noexcept
{
    if (m_freeSlotStack.empty())
    {
        return SlotCount();
    }

    const std::uint32_t slotIdx = m_freeSlotStack.back();
    m_freeSlotStack.pop_back();
    return slotIdx;
}

void CIflInferScheduler::ReleaseFreeSlot(const std::uint32_t slotIdx) noexcept
{
    if (slotIdx < SlotCount())
    {
        m_freeSlotStack.push_back(slotIdx);
    }
}

bool CIflInferScheduler::HasPendingPrefill() const noexcept
{
    for (const auto& slot : m_slots)
    {
        if (slot.NeedsPrefill())
        {
            return true;
        }
    }
    return false;
}

bool CIflInferScheduler::HasDecodeReadySlots() const noexcept
{
    for (const auto& slot : m_slots)
    {
        if (slot.IsDecodeReady())
        {
            return true;
        }
    }
    return false;
}

bool CIflInferScheduler::CanRunDecode() const noexcept
{
    if (m_activeCount == 0)
    {
        return false;
    }
    if (m_llmBackend == nullptr || !m_llmBackend->HasModel())
    {
        return true;
    }
    return HasDecodeReadySlots();
}

bool CIflInferScheduler::IsEogToken(const std::int32_t token) const noexcept
{
    if (m_llmBackend == nullptr)
    {
        return false;
    }
    return m_llmBackend->IsEogToken(token);
}

// ---- OnSdpMsg: accumulate only ----
// HandleInput() will call OnIdle() after the current message drain finishes, so
// there is no need to self-post a "continue" message here. New requests enter
// the staged queue, while evicted requests are parked in the local cached queue.

void CIflInferScheduler::OnGpuSubmitMsg(INFERLOOP::CGpuSubmitMsg& msg) noexcept
{
    ++m_submitted;
    const auto now = runtime::socket::SteadyClockUs();
    std::uint64_t absDeadline = 0;
    if (msg.m_deadlineBudgetUs > 0)
    {
        absDeadline = now + msg.m_deadlineBudgetUs;
    }

    PendingJob job{msg.m_requestId, msg.m_maxNewTokens, msg.m_promptTokens,
                   now, 0, msg.m_reservedKvBytes, msg.m_reservedTokens,
                   msg.m_srcServiceType, msg.m_srcServiceId,
                   absDeadline};

    if (QueuedJobCount() >= m_maxCachedJobs)
    {
        ++m_queueFullRejects;
        ++m_completed;
        SendResult(job, INFERLOOP::EN_STATUS_QUEUE_FULL, 0,
                   (now > job.submitTsUs) ? (now - job.submitTsUs) : 0, 0);
        return;
    }

    m_stagedJobs.push_back(std::move(job));
}

// ---- OnIdle: single entry point into continuous batching ----

void CIflInferScheduler::OnIdle() noexcept
{
    RunContinuousBatchIfIdle();
}

void CIflInferScheduler::RunContinuousBatchIfIdle(const bool allowDrainNewRequests) noexcept
{
    if (m_batchRunning)
    {
        return;
    }

    m_batchRunning = true;
    m_allowBatchDrainNewRequests = allowDrainNewRequests;
    RunContinuousBatch();
    m_allowBatchDrainNewRequests = true;
    m_batchRunning = false;
}

// ---- RunContinuousBatch: simple decode-first scheduling rounds ----
//
// Each loop iteration:
//   1) Admits cached jobs first, then staged jobs
//   2) Gives decode-ready slots one decode batch
//   3) Gives prompt work at most one fairness-bounded prefill batch
//   4) Drains new messages and retries admission
//
// This keeps the hot path explicit while using a single reactive eviction path.

void CIflInferScheduler::RunContinuousBatch() noexcept
{
    if (m_allowBatchDrainNewRequests)
    {
        DrainNewRequests();
    }

    for (;;)
    {
        const auto roundId = m_batchTraceNextRoundId++;
        m_batchTraceCurrentRoundId = roundId;
        TraceBatchFunction("round-enter", "RunContinuousBatch", roundId);

        EnforceDeadlines();

        if (QueuedJobCount() == 0U && m_activeCount == 0)
        {
            TraceBatchFunction("round-return-no-work", "RunContinuousBatch", roundId);
            m_batchTraceCurrentRoundId = 0;
            return;
        }

        std::uint32_t queuedJobs = AdmitStagedJobs();
        bool ranDecode = false;
        bool ranPrefill = false;
        if (CanRunDecode())
        {
            TraceBatchFunction("before-decode", "RunContinuousBatch", roundId);
            ranDecode = RunDecodeStep();
            TraceBatchFunction("after-decode", "RunContinuousBatch", roundId);
        }

        if (HasPendingPrefill())
        {
            TraceBatchFunction("before-prefill", "RunContinuousBatch", roundId);
            ranPrefill = PrefillOneBatch();
            TraceBatchFunction("after-prefill", "RunContinuousBatch", roundId);
        }

        if (!ranDecode && CanRunDecode())
        {
            TraceBatchFunction("before-decode", "RunContinuousBatch", roundId);
            ranDecode = RunDecodeStep();
            TraceBatchFunction("after-decode", "RunContinuousBatch", roundId);
        }

        if (m_allowBatchDrainNewRequests)
        {
            DrainNewRequests();
        }
        queuedJobs = AdmitStagedJobs();
        if (m_batchTraceEnabled)
        {
            SafeTracePrint(stderr,
                           "[infer-trace] t_us={} round={} round-summary ranPrefill={} "
                           "ranDecode={} queued={} staged={} cached={} active={} "
                           "pendingPrefill={} decodeReady={} kv={}/{}\n",
                           runtime::socket::SteadyClockUs(),
                           roundId,
                           ranPrefill ? 1 : 0,
                           ranDecode ? 1 : 0,
                           queuedJobs,
                           m_stagedJobs.size(),
                           m_cachedJobs.size(),
                           m_activeCount,
                           HasPendingPrefill() ? 1 : 0,
                           HasDecodeReadySlots() ? 1 : 0,
                           m_kvTokensUsed,
                           m_tokenCapacity);
        }

        if (m_activeCount > 0
            && m_llmBackend != nullptr
            && m_llmBackend->HasModel()
            && !ranDecode
            && !ranPrefill)
        {
            RUNTIME_CORE_RUN_WARNING_LOG("[infer-sched] stalled scheduling round: "
                                "activeSlots={}, queuedJobs={}, pendingPrefill={}, "
                                "decodeReady={}, kvTokensUsed={}/{}, cachedJobs={}; "
                                "evicting one victim",
                                m_activeCount,
                                queuedJobs,
                                HasPendingPrefill(),
                                HasDecodeReadySlots(),
                                m_kvTokensUsed,
                                m_tokenCapacity,
                                m_cachedJobs.size());
            (void)EvictVictim();
        }

        if (QueuedJobCount() == 0U && m_activeCount == 0)
        {
            TraceBatchFunction("round-return-drained", "RunContinuousBatch", roundId);
            m_batchTraceCurrentRoundId = 0;
            return;
        }

        TraceBatchFunction("round-continue", "RunContinuousBatch", roundId);
    }
}

// ---- DrainNewRequests: pull from reactor message queue between steps ----
// No artificial cap -- drain everything available.

void CIflInferScheduler::DrainNewRequests() noexcept
{
    const auto roundId = m_batchTraceCurrentRoundId;
    std::uint32_t drainedMsgs = 0;
    this->processQueuedMessages([this, &drainedMsgs](runtime::Message* message) noexcept {
        this->processMessage(message);
        if (message != nullptr)
        {
            this->deallocateMessage(message);
        }
        ++drainedMsgs;
    });

    if (m_batchTraceEnabled)
    {
        SafeTracePrint(stderr,
                       "[infer-trace] t_us={} round={} DrainNewRequests drainedMsgs={} "
                       "staged={} cached={} active={}\n",
                       runtime::socket::SteadyClockUs(),
                       roundId,
                       drainedMsgs,
                       m_stagedJobs.size(),
                       m_cachedJobs.size(),
                       m_activeCount);
    }
}

// ---- EnforceDeadlines: evict expired requests at round boundaries ----
// Scans staged jobs, cached jobs, and active slots. Requests whose absolute
// deadline (converted from the client-supplied relative budget on receipt)
// has passed are immediately returned with DEADLINE_EXCEEDED. This is the
// server-side half of the deterministic admission contract: the client
// declares how long it is willing to wait, and the server honours that
// declaration at every scheduling boundary -- no timers, just steady_clock
// comparisons.

std::uint32_t CIflInferScheduler::EnforceDeadlines() noexcept
{
    const auto now = runtime::socket::SteadyClockUs();
    std::uint32_t expired = 0;

    for (auto it = m_stagedJobs.begin(); it != m_stagedJobs.end();)
    {
        if (it->deadlineUs > 0 && now >= it->deadlineUs)
        {
            ++expired;
            ++m_deadlineExceeded;
            ++m_completed;
            const std::uint64_t e2e = (now > it->submitTsUs) ? (now - it->submitTsUs) : 0;
            SendResult(*it, INFERLOOP::EN_STATUS_DEADLINE_EXCEEDED, 0, e2e, 0);
            it = m_stagedJobs.erase(it);
        }
        else
        {
            ++it;
        }
    }

    for (auto it = m_cachedJobs.begin(); it != m_cachedJobs.end();)
    {
        if (it->deadlineUs > 0 && now >= it->deadlineUs)
        {
            ++expired;
            ++m_deadlineExceeded;
            ++m_completed;
            const std::uint64_t e2e = (now > it->submitTsUs) ? (now - it->submitTsUs) : 0;
            SendResult(*it, INFERLOOP::EN_STATUS_DEADLINE_EXCEEDED, it->ttftUs, e2e, 0);
            it = m_cachedJobs.erase(it);
        }
        else
        {
            ++it;
        }
    }

    for (std::uint32_t i = 0; i < m_maxSeqSlots; ++i)
    {
        auto& slot = m_slots[i];
        if (!slot.active) { continue; }
        if (slot.deadlineUs == 0) { continue; }
        if (now >= slot.deadlineUs)
        {
            ++expired;
            ++m_deadlineExceeded;
            FinalizeSlot(i, INFERLOOP::EN_STATUS_DEADLINE_EXCEEDED,
                         false, true, false);
        }
    }

    return expired;
}

// ---- AdmitStagedJobs: try one pass over the staged queue ----
// Scan each currently queued job at most once per call. Cached jobs go first;
// jobs that cannot be admitted in this pass are rotated to the back.
//
std::uint32_t CIflInferScheduler::AdmitStagedJobs() noexcept
{
    const auto roundId = m_batchTraceCurrentRoundId;
    if (QueuedJobCount() == 0U)
    {
        return 0;
    }

    auto processQueue = [this](std::deque<PendingJob>& queue) noexcept {
        const std::size_t queuedCount = queue.size();
        for (std::size_t i = 0; i < queuedCount; ++i)
        {
            PendingJob job = queue.front();
            queue.pop_front();

            if (!TryAdmitOne(job))
            {
                queue.push_back(std::move(job));
            }
        }
    };

    processQueue(m_cachedJobs);
    processQueue(m_stagedJobs);

    if (m_batchTraceEnabled)
    {
        SafeTracePrint(stderr,
                       "[infer-trace] t_us={} round={} AdmitStagedJobs queued={} "
                       "remainingStaged={} remainingCached={} active={}\n",
                       runtime::socket::SteadyClockUs(),
                       roundId,
                       QueuedJobCount(),
                       m_stagedJobs.size(),
                       m_cachedJobs.size(),
                       m_activeCount);
    }

    return QueuedJobCount();
}

// ---- TryAdmitOne: admit a single job ----
// New requests and cached requests share the same reactive admission path.
// Admission reserves prompt tokens immediately; decode growth may later evict
// an older running request back into the local cached queue.

bool CIflInferScheduler::TryAdmitOne(PendingJob job) noexcept
{
    const std::uint32_t pl = NormalizePromptTokens(job);
    const std::uint32_t mt = NormalizeMaxTokens(job);
    const std::uint32_t rt = NormalizeReservedTokens(job);

    if (rt > m_tokenCapacity)
    {
        ++m_overflowRejects;
        ++m_completed;
        const auto now = runtime::socket::SteadyClockUs();
        SendResult(job, INFERLOOP::EN_STATUS_KV_OVERFLOW_REJECT, 0,
                   (now > job.submitTsUs) ? (now - job.submitTsUs) : 0, 0);
        return true;
    }

    while (!HasFreeTokens(pl) || !HasFreeSlot())
    {
        if (EvictVictim() == 0U)
        {
            return false;
        }
    }

    const std::uint32_t nSlots = SlotCount();
    const std::uint32_t freeIdx = AcquireFreeSlot();
    if (freeIdx >= nSlots)
    {
        return false;
    }

    SeqSlot& sl = m_slots[freeIdx];
    sl.Admit(std::move(job), pl, mt, rt, runtime::socket::SteadyClockUs());
    ++m_activeCount;
    m_kvTokensUsed += sl.KvTokensReserved();

    return true;
}

// ---- EvictVictim: choose one active request to preempt and cache ----
// The policy mirrors the vLLM-style reactive path: when headroom runs out,
// evict the oldest decode-ready sequence, otherwise the oldest active sequence.

std::uint32_t CIflInferScheduler::EvictVictim() noexcept
{
    const std::uint32_t nSlots = SlotCount();
    std::uint32_t victimIdx = std::numeric_limits<std::uint32_t>::max();
    std::uint32_t oldestDecodeReadyIdx = std::numeric_limits<std::uint32_t>::max();
    std::uint64_t oldestDecodeReadyAdmitTsUs = std::numeric_limits<std::uint64_t>::max();
    std::uint32_t oldestActiveIdx = std::numeric_limits<std::uint32_t>::max();
    std::uint64_t oldestActiveAdmitTsUs = std::numeric_limits<std::uint64_t>::max();

    for (std::uint32_t s = 0; s < nSlots; ++s)
    {
        const auto& sl = m_slots[s];
        if (!sl.active)
        {
            continue;
        }

        if (sl.admitTsUs < oldestActiveAdmitTsUs)
        {
            oldestActiveAdmitTsUs = sl.admitTsUs;
            oldestActiveIdx = s;
        }

        if (sl.IsDecodeReady() && sl.admitTsUs < oldestDecodeReadyAdmitTsUs)
        {
            oldestDecodeReadyAdmitTsUs = sl.admitTsUs;
            oldestDecodeReadyIdx = s;
        }
    }

    victimIdx = (oldestDecodeReadyIdx < nSlots) ? oldestDecodeReadyIdx : oldestActiveIdx;
    if (victimIdx >= nSlots)
    {
        return 0;
    }

    const std::uint32_t freed = m_slots[victimIdx].KvTokensReserved();
    EvictSlot(victimIdx);
    return freed;
}

void CIflInferScheduler::FinalizeSlot(
    const std::uint32_t slotIdx, const std::int32_t status,
    const bool requeueToCache, const bool countGeneratedTokens,
    const bool countPreemption) noexcept
{
    auto& sl = m_slots[slotIdx];
    if (!sl.active)
    {
        return;
    }

    const std::uint32_t actualTokens = sl.KvTokensReserved();
    const std::uint32_t generatedTokens = sl.generated;
    const std::uint64_t ttftUs = sl.ttftUs;
    PendingJob job = std::move(sl.job);

    if (m_llmBackend != nullptr)
    {
        m_llmBackend->RemoveSequence(static_cast<std::int32_t>(slotIdx));
    }

    if (m_kvTokensUsed >= actualTokens)
    {
        m_kvTokensUsed -= actualTokens;
    }
    else
    {
        m_kvTokensUsed = 0U;
    }

    if (countGeneratedTokens)
    {
        m_tokens += generatedTokens;
    }

    if (requeueToCache && QueuedJobCount() < m_maxCachedJobs)
    {
        job.ttftUs = ttftUs;
        m_cachedJobs.push_back(std::move(job));
    }
    else
    {
        ++m_completed;
        const auto now = runtime::socket::SteadyClockUs();
        SendResult(job, status, ttftUs,
                   (now > job.submitTsUs) ? (now - job.submitTsUs) : 0,
                   generatedTokens);
    }

    if (countPreemption)
    {
        ++m_preemptions;
    }

    sl.Reset();
    ReleaseFreeSlot(slotIdx);
    if (m_activeCount > 0)
    {
        --m_activeCount;
    }
}

void CIflInferScheduler::EvictSlot(const std::uint32_t slotIdx) noexcept
{
    if (slotIdx >= SlotCount())
    {
        return;
    }

    const auto& sl = m_slots[slotIdx];
    if (!sl.active)
    {
        return;
    }

    if (m_batchTraceEnabled)
    {
        SafeTracePrint(stderr,
                       "[infer-trace] t_us={} round={} evict slot={} requestId={} "
                       "generated={} promptLen={} active={} staged={} cached={} kv={}/{} "
                       "preemptions={}\n",
                       runtime::socket::SteadyClockUs(),
                       m_batchTraceCurrentRoundId,
                       slotIdx,
                       sl.job.requestId,
                       sl.generated,
                       sl.promptLen,
                       m_activeCount,
                       m_stagedJobs.size(),
                       m_cachedJobs.size(),
                       m_kvTokensUsed,
                       m_tokenCapacity,
                       m_preemptions);
    }

    FinalizeSlot(slotIdx, INFERLOOP::EN_STATUS_PREEMPTED, true, false, true);
}

// ---- PrefillOneBatch: run at most ONE prefill batch ----
// Returns true if a llama prefill batch actually ran.

bool CIflInferScheduler::PrefillOneBatch() noexcept
{
    const auto roundId = m_batchTraceCurrentRoundId;
    if (m_activeCount == 0)
    {
        return false;
    }

    if (m_llmBackend == nullptr)
    {
        return false;
    }
    const bool hasModel = m_llmBackend->HasModel();

    if (!HasPendingPrefill())
    {
        return false;
    }

    auto failPrefillSlot = [this](const std::uint32_t slotIdx) {
        ++m_prefillFails;
        FinalizeSlot(slotIdx, INFERLOOP::EN_STATUS_DECODE_FAIL, false, false, false);
    };

    const int nVocab = m_vocabSize;
    const std::uint32_t batchLimit = m_llmBackend->BatchLimit();
    std::uint32_t decodeReadyCount = 0;
    for (const auto& slot : m_slots)
    {
        if (slot.IsDecodeReady())
        {
            ++decodeReadyCount;
        }
    }
    const std::uint32_t tokenBudget = batchLimit;
    if (tokenBudget == 0U)
    {
        return false;
    }
    std::uint32_t slotTokenBudget = tokenBudget;
    if (HasDecodeReadySlots())
    {
        slotTokenBudget = m_llmBackend->UBatchLimit();
        if (slotTokenBudget == 0U || slotTokenBudget > tokenBudget)
        {
            slotTokenBudget = tokenBudget;
        }
    }
    std::vector<CIflLlmBatchToken> batchTokens;
    batchTokens.reserve(tokenBudget);

    std::vector<std::pair<std::uint32_t, std::int32_t>> lastPromptLogits;
    lastPromptLogits.reserve(m_activeCount);
    std::uint32_t prefillTouchedSlots = 0;
    std::uint32_t prefillCarryOverSlots = 0;
    std::uint32_t prefillFirstTouchCount = 0;
    std::uint64_t prefillFirstTouchWaitUs = 0;
    std::uint64_t prefillFirstTouchWaitUsMax = 0;
    std::uint64_t prefillAdmitWaitUs = 0;
    std::uint64_t prefillAdmitWaitUsMax = 0;

    for (std::uint32_t s = 0; s < SlotCount(); ++s)
    {
        if (batchTokens.size() >= tokenBudget)
        {
            break;
        }

        auto& sl = m_slots[s];
        if (!sl.NeedsPrefill())
        {
            continue;
        }

        std::uint32_t slotTokensInBatch = 0;
        while (sl.prefillCursor < sl.promptLen &&
               batchTokens.size() < tokenBudget &&
               slotTokensInBatch < slotTokenBudget)
        {
            if (slotTokensInBatch == 0)
            {
                ++prefillTouchedSlots;
                if (sl.firstPrefillTsUs == 0)
                {
                    const auto nowUs = runtime::socket::SteadyClockUs();
                    sl.firstPrefillTsUs = nowUs;
                    ++prefillFirstTouchCount;

                    const std::uint64_t firstTouchWaitUs =
                        (nowUs > sl.job.submitTsUs)
                            ? (nowUs - sl.job.submitTsUs)
                            : std::uint64_t{0};
                    const std::uint64_t admitWaitUs =
                        (nowUs > sl.admitTsUs)
                            ? (nowUs - sl.admitTsUs)
                            : std::uint64_t{0};
                    prefillFirstTouchWaitUs += firstTouchWaitUs;
                    prefillAdmitWaitUs += admitWaitUs;
                    prefillFirstTouchWaitUsMax =
                        std::max(prefillFirstTouchWaitUsMax, firstTouchWaitUs);
                    prefillAdmitWaitUsMax =
                        std::max(prefillAdmitWaitUsMax, admitWaitUs);
                }
            }

            // This backend models prompt length, not prompt content.
            const bool isLastPromptToken = (sl.prefillCursor + 1U == sl.promptLen);
            batchTokens.push_back(CIflLlmBatchToken{
                MakeSyntheticPromptToken(sl.prefillCursor, nVocab),
                static_cast<std::int32_t>(sl.prefillCursor),
                static_cast<std::int32_t>(s),
                isLastPromptToken});
            ++sl.prefillCursor;
            ++slotTokensInBatch;
            if (isLastPromptToken)
            {
                lastPromptLogits.emplace_back(
                    s, static_cast<std::int32_t>(batchTokens.size() - 1U));
            }
        }

        if (slotTokensInBatch > 0 && sl.NeedsPrefill())
        {
            ++prefillCarryOverSlots;
        }
    }

    if (batchTokens.empty())
    {
        return false;
    }

    ++m_prefillBatchCount;
    if (m_batchTraceEnabled)
    {
        SafeTracePrint(stderr,
                       "[infer-trace] t_us={} round={} before-llama-prefill "
                       "batchTokens={} tokenBudget={} slotTokenBudget={} batchLimit={} "
                       "active={} decodeReady={} queued={}\n",
                       runtime::socket::SteadyClockUs(),
                       roundId,
                       batchTokens.size(),
                       tokenBudget,
                       slotTokenBudget,
                       batchLimit,
                       m_activeCount,
                       decodeReadyCount,
                       QueuedJobCount());
    }
    const auto prefillDecodeT0 = runtime::socket::SteadyClockUs();
    int prefillRc = 0;
    if (hasModel)
    {
        prefillRc = m_llmBackend->RunBatch(
            EIflLlmBatchKind::Prefill,
            batchTokens.data(),
            static_cast<std::int32_t>(batchTokens.size()));
    }
    const auto prefillDecodeT1 = runtime::socket::SteadyClockUs();
    m_lastPrefillStepUs = hasModel
        ? (prefillDecodeT1 - prefillDecodeT0)
        : (batchTokens.size() * K_MOCK_PREFILL_US_PER_TOKEN);
    m_prefillGpuTimeUs += m_lastPrefillStepUs;
    if (m_batchTraceEnabled)
    {
        SafeTracePrint(stderr,
                       "[infer-trace] t_us={} round={} after-llama-prefill rc={} "
                       "stepUs={} active={} queued={} kv={}/{}\n",
                       runtime::socket::SteadyClockUs(),
                       roundId,
                       prefillRc,
                       m_lastPrefillStepUs,
                       m_activeCount,
                       QueuedJobCount(),
                       m_kvTokensUsed,
                       m_tokenCapacity);
    }
    if (prefillRc != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[infer-sched] prefill decode failed");
        for (std::uint32_t s = 0; s < SlotCount(); ++s)
        {
            if (m_slots[s].IsPrefillPhase())
            {
                failPrefillSlot(s);
            }
        }
        return false;
    }

    {
        const auto pfSampleT0 = runtime::socket::SteadyClockUs();
        const bool hasSampledTokens = m_llmBackend->HasSampledTokens();
        for (const auto& entry : lastPromptLogits)
        {
            const auto slotIdx = entry.first;
            const auto logitsIdx = entry.second;
            auto& sl = m_slots[slotIdx];
            if (!sl.IsPrefillPhase())
            {
                continue;
            }
            std::int32_t best = -1;
            if (!hasModel)
            {
                best = MakeSyntheticGeneratedToken(sl.job.requestId, 0U, nVocab);
            }
            else if (hasSampledTokens)
            {
                best = m_llmBackend->GetSampledToken(logitsIdx);
            }
            else
            {
                const float* logits = m_llmBackend->GetLogits(logitsIdx);
                if (logits != nullptr)
                {
                    best = GreedyArgmax(logits, nVocab);
                }
            }
            if (best < 0)
            {
                failPrefillSlot(slotIdx);
                continue;
            }
            if (sl.ttftUs == 0)
            {
                sl.ttftUs = runtime::socket::SteadyClockUs() - sl.job.submitTsUs;
                sl.job.ttftUs = sl.ttftUs;

                INFERLOOP::CGpuFirstTokenMsg ftMsg;
                ftMsg.m_requestId = sl.job.requestId;
                ftMsg.m_srcServiceType = sl.job.srcServiceType;
                ftMsg.m_srcServiceId = sl.job.srcServiceId;
                (void)runtime::sendMessage(ftMsg, sl.job.srcServiceType, sl.job.srcServiceId);
            }
            sl.lastToken = best;
            sl.generated = 1;

            if (IsEogToken(best) || sl.maxTokens <= 1U)
            {
                CompleteSlot(slotIdx, INFERLOOP::EN_STATUS_OK);
            }
        }
        m_prefillSamplingTimeUs += runtime::socket::SteadyClockUs() - pfSampleT0;
    }

    const auto completedSlots = static_cast<std::uint32_t>(lastPromptLogits.size());
    m_prefillTokens += batchTokens.size();
    m_prefillTouchedSlots += prefillTouchedSlots;
    m_prefillCompletedSlots += completedSlots;
    m_prefillCarryOverSlots += prefillCarryOverSlots;
    m_prefillFirstTouchCount += prefillFirstTouchCount;
    m_prefillFirstTouchWaitUs += prefillFirstTouchWaitUs;
    m_prefillAdmitWaitUs += prefillAdmitWaitUs;
    m_prefillFirstTouchWaitUsMax =
        std::max(m_prefillFirstTouchWaitUsMax, prefillFirstTouchWaitUsMax);
    m_prefillAdmitWaitUsMax =
        std::max(m_prefillAdmitWaitUsMax, prefillAdmitWaitUsMax);

    (void)prefillFirstTouchCount;
    (void)prefillFirstTouchWaitUs;
    (void)prefillAdmitWaitUs;
    RUNTIME_CORE_RUN_DEBUG_LOG("[prefill-batch] tokens={}/{}, budget={}, active={}/{}, kv={}/{}",
                      batchTokens.size(), tokenBudget,
                      slotTokenBudget,
                      m_activeCount, m_maxSeqSlots,
                      m_kvTokensUsed, m_tokenCapacity);

    return true;
}

// ---- RunDecodeStep: single decode iteration for all active sequences ----

bool CIflInferScheduler::RunDecodeStep() noexcept
{
    const auto roundId = m_batchTraceCurrentRoundId;
    if (m_activeCount == 0)
    {
        return false;
    }

    if (m_llmBackend == nullptr)
    {
        return false;
    }
    const bool hasModel = m_llmBackend->HasModel();

    const int nVocab = m_vocabSize;
    auto& idx = m_decodeActiveIdx;
    std::vector<CIflLlmBatchToken> batchTokens;
    batchTokens.reserve(m_maxSeqSlots);

    idx.clear();
    for (std::uint32_t s = 0; s < SlotCount(); ++s)
    {
        if (!m_slots[s].IsDecodeReady())
        {
            continue;
        }

        batchTokens.push_back(CIflLlmBatchToken{
            m_slots[s].lastToken,
            static_cast<std::int32_t>(m_slots[s].promptLen + m_slots[s].generated - 1U),
            static_cast<std::int32_t>(s),
            true});
        idx.push_back(s);
    }

    if (batchTokens.empty()) { return false; }

    const std::uint32_t decodeTokens = static_cast<std::uint32_t>(batchTokens.size());
    if (m_kvTokensUsed + decodeTokens > m_tokenCapacity)
    {
        bool evicted = false;
        std::uint32_t plannedDecodeTokens = decodeTokens;
        while (m_kvTokensUsed + plannedDecodeTokens > m_tokenCapacity)
        {
            const std::uint32_t freed = EvictVictim();
            if (freed == 0)
            {
                break;
            }
            evicted = true;
            if (plannedDecodeTokens > 0U)
            {
                --plannedDecodeTokens;
            }
        }

        if (evicted)
        {
            RUNTIME_CORE_RUN_WARNING_LOG("[infer-sched] decode overflow: evicted victim(s), "
                                "decodeTokens={} remainingDecodeTokens={} kvTokensUsed={}/{}, "
                                "activeSlots={}, queuedJobs={}",
                                decodeTokens,
                                plannedDecodeTokens,
                                m_kvTokensUsed,
                                m_tokenCapacity,
                                m_activeCount,
                                QueuedJobCount());
            return true;
        }

        RUNTIME_CORE_RUN_ERROR_LOG("[infer-sched] decode overflow without evictable victim: "
                          "decodeTokens={} kvTokensUsed={}/{}, activeSlots={}, queuedJobs={}",
                          decodeTokens,
                          m_kvTokensUsed,
                          m_tokenCapacity,
                          m_activeCount,
                          QueuedJobCount());
        for (const auto s : idx)
        {
            CompleteSlot(s, INFERLOOP::EN_STATUS_DECODE_FAIL);
            ++m_decodeFails;
        }
        return true;
    }

    ++m_decodeBatchCount;
    if (m_batchTraceEnabled)
    {
        SafeTracePrint(stderr,
                       "[infer-trace] t_us={} round={} before-llama-decode "
                       "batchTokens={} active={} decodeReady={} queued={} kv={}/{}\n",
                       runtime::socket::SteadyClockUs(),
                       roundId,
                       batchTokens.size(),
                       m_activeCount,
                       idx.size(),
                       QueuedJobCount(),
                       m_kvTokensUsed,
                       m_tokenCapacity);
    }
    const auto decodeT0 = runtime::socket::SteadyClockUs();
    int rc = 0;
    if (hasModel)
    {
        rc = m_llmBackend->RunBatch(
            EIflLlmBatchKind::Decode,
            batchTokens.data(),
            static_cast<std::int32_t>(batchTokens.size()));
    }
    const auto decodeT1 = runtime::socket::SteadyClockUs();
    m_lastDecodeStepUs = hasModel
        ? (decodeT1 - decodeT0)
        : (decodeTokens * K_MOCK_DECODE_US_PER_TOKEN);
    m_decodeGpuTimeUs += m_lastDecodeStepUs;
    if (m_batchTraceEnabled)
    {
        SafeTracePrint(stderr,
                       "[infer-trace] t_us={} round={} after-llama-decode rc={} "
                       "stepUs={} active={} queued={} kv={}/{}\n",
                       runtime::socket::SteadyClockUs(),
                       roundId,
                       rc,
                       m_lastDecodeStepUs,
                       m_activeCount,
                       QueuedJobCount(),
                       m_kvTokensUsed,
                       m_tokenCapacity);
    }
    if (rc != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[infer-sched] decode failed, rc={}", rc);
        for (const auto s : idx)
        {
            CompleteSlot(s, INFERLOOP::EN_STATUS_DECODE_FAIL);
            ++m_decodeFails;
        }
        return true;
    }

    m_kvTokensUsed += decodeTokens;

    const auto sampleT0 = runtime::socket::SteadyClockUs();
    const bool hasSampledTokens = m_llmBackend->HasSampledTokens();
    for (std::uint32_t i = 0; i < static_cast<std::uint32_t>(idx.size()); ++i)
    {
        const auto s = idx[i];
        auto& sl = m_slots[s];
        std::int32_t best = -1;
        if (!hasModel)
        {
            best = MakeSyntheticGeneratedToken(sl.job.requestId, sl.generated, nVocab);
        }
        else if (hasSampledTokens)
        {
            best = m_llmBackend->GetSampledToken(static_cast<std::int32_t>(i));
        }
        else
        {
            const float* logits = m_llmBackend->GetLogits(static_cast<std::int32_t>(i));
            if (logits != nullptr)
            {
                best = GreedyArgmax(logits, nVocab);
            }
        }
        if (best < 0)
        {
            ++m_decodeFails;
            CompleteSlot(s, INFERLOOP::EN_STATUS_DECODE_FAIL);
            continue;
        }
        sl.lastToken = best;
        ++sl.generated;
        ++m_decodeTokensGenerated;

        if (IsEogToken(best) || sl.generated >= sl.maxTokens)
        {
            CompleteSlot(s, INFERLOOP::EN_STATUS_OK);
        }
    }
    m_decodeSamplingTimeUs += runtime::socket::SteadyClockUs() - sampleT0;
    return true;
}

// ---- CompleteSlot: finish a sequence and release its KV tokens ----

void CIflInferScheduler::CompleteSlot(const std::uint32_t slotIdx, const std::int32_t status) noexcept
{
    const auto roundId = m_batchTraceCurrentRoundId;
    auto& sl = m_slots[slotIdx];
    if (!sl.active)
    {
        return;
    }

    const auto requestId = sl.job.requestId;
    const auto generated = sl.generated;
    if (m_batchTraceEnabled)
    {
        SafeTracePrint(stderr,
                       "[infer-trace] t_us={} round={} CompleteSlot slot={} requestId={} "
                       "status={} generated={} promptLen={} active={} queued={}\n",
                       runtime::socket::SteadyClockUs(),
                       roundId,
                       slotIdx,
                       requestId,
                       status,
                       generated,
                       sl.promptLen,
                       m_activeCount,
                       QueuedJobCount());
    }

    FinalizeSlot(slotIdx, status, false, true, false);

    if (m_batchTraceEnabled)
    {
        SafeTracePrint(stderr,
                       "[infer-trace] t_us={} round={} CompleteSlot-done slot={} requestId={} "
                       "status={} active={} queued={} kv={}/{}\n",
                       runtime::socket::SteadyClockUs(),
                       roundId,
                       slotIdx,
                       requestId,
                       status,
                       m_activeCount,
                       QueuedJobCount(),
                       m_kvTokensUsed,
                       m_tokenCapacity);
    }
}

// ---- ResetAllSlots: emergency cleanup of all active sequences ----

void CIflInferScheduler::ResetAllSlots() noexcept
{
    // Use m_slots.size() (actual allocated capacity) rather than SlotCount()
    // (m_maxSeqSlots default), in case OnExit is called before OnInit completes.
    for (std::uint32_t s = 0; s < static_cast<std::uint32_t>(m_slots.size()); ++s)
    {
        if (m_slots[s].active)
        {
            CompleteSlot(s, INFERLOOP::EN_STATUS_DECODE_FAIL);
        }
    }
}

// ---- SendResult ----

void CIflInferScheduler::SendResult(
    const PendingJob& job, std::int32_t status,
    std::uint64_t ttftUs, std::uint64_t e2eUs,
    std::uint32_t tokenCount) noexcept
{
    const auto roundId = m_batchTraceCurrentRoundId;
    INFERLOOP::CGpuCompleteMsg rsp;
    rsp.m_requestId = job.requestId;
    rsp.m_statusCode = status;
    rsp.m_ttftUs = ttftUs;
    rsp.m_e2eUs = e2eUs;
    rsp.m_tokenCount = tokenCount;
    rsp.m_itlUs = (tokenCount > 0 && e2eUs > ttftUs)
        ? ((e2eUs - ttftUs) / static_cast<std::uint64_t>(tokenCount))
        : 0;
    rsp.m_lastDecodeStepUs = m_lastDecodeStepUs;
    const auto queued = QueuedJobCount();
    std::uint32_t totalTasks = queued + m_activeCount;
    if (status != INFERLOOP::EN_STATUS_QUEUE_FULL
        && status != INFERLOOP::EN_STATUS_KV_OVERFLOW_REJECT
        && totalTasks > 0U)
    {
        --totalTasks;
    }
    rsp.m_queueSlotsRemaining = (m_maxCachedJobs > queued) ? (m_maxCachedJobs - queued) : 0U;
    rsp.m_totalTaskCapacity = m_maxSeqSlots + m_maxCachedJobs;
    rsp.m_totalTasksInSystem = totalTasks;
    rsp.m_activeCount = m_activeCount;
    rsp.m_queuedCount = queued;

    if (m_batchTraceEnabled)
    {
        SafeTracePrint(stderr,
                       "[infer-trace] t_us={} round={} before-send-result requestId={} "
                       "status={} ttftUs={} e2eUs={} tokenCount={} dstType={} dstId={}\n",
                       runtime::socket::SteadyClockUs(),
                       roundId,
                       job.requestId,
                       status,
                       ttftUs,
                       e2eUs,
                       tokenCount,
                       job.srcServiceType,
                       job.srcServiceId);
    }
    (void)runtime::sendMessage(rsp, job.srcServiceType, job.srcServiceId);
    if (m_batchTraceEnabled)
    {
        SafeTracePrint(stderr,
                       "[infer-trace] t_us={} round={} after-send-result requestId={} "
                       "status={} queueSlotsRemaining={} totalTasks={}/{}\n",
                       runtime::socket::SteadyClockUs(),
                       roundId,
                       job.requestId,
                       status,
                       rsp.m_queueSlotsRemaining,
                       rsp.m_totalTasksInSystem,
                       rsp.m_totalTaskCapacity);
    }
}

// ---- OnTimeout: periodic stats only, never drives scheduling ----

void CIflInferScheduler::OnTimeout([[maybe_unused]] CTimerHandler* pTimerHandler)
{
    const std::uint64_t nowUs = runtime::socket::SteadyClockUs();
    const std::uint64_t reportUs =
        (m_lastReportTsUs > 0 && nowUs > m_lastReportTsUs) ? (nowUs - m_lastReportTsUs) : 0ULL;
    if (reportUs == 0)
    {
        m_lastReportTsUs = nowUs;
        return;
    }

    const std::uint64_t totalBatchCount = m_prefillBatchCount + m_decodeBatchCount;
    const std::uint64_t totalGpuTimeUs = m_prefillGpuTimeUs + m_decodeGpuTimeUs;
    const std::uint64_t totalSamplingTimeUs = m_prefillSamplingTimeUs + m_decodeSamplingTimeUs;

    const bool hasReportableWork =
        (m_submitted > 0) || (m_completed > 0) || (m_tokens > 0) || (totalBatchCount > 0) ||
        (m_overflowRejects > 0) || (m_queueFullRejects > 0) || (m_prefillFails > 0) ||
        (m_decodeFails > 0) || (m_preemptions > 0) || (m_deadlineExceeded > 0) ||
        (totalGpuTimeUs > 0) || (totalSamplingTimeUs > 0);
    if (!hasReportableWork && reportUs < K_MIN_STATS_REPORT_US)
    {
        return;
    }
    m_lastReportTsUs = nowUs;

    const double reportSec = static_cast<double>(reportUs) / 1'000'000.0;
    const double rateScale = (reportUs > 0)
        ? (1'000'000.0 / static_cast<double>(reportUs))
        : 0.0;
    const std::uint64_t totalGpuUsPerBatch =
        (totalBatchCount > 0) ? (totalGpuTimeUs / totalBatchCount) : 0ULL;
    const std::uint64_t prefillGpuUsPerBatch =
        (m_prefillBatchCount > 0) ? (m_prefillGpuTimeUs / m_prefillBatchCount) : 0ULL;
    const std::uint64_t decodeGpuUsPerBatch =
        (m_decodeBatchCount > 0) ? (m_decodeGpuTimeUs / m_decodeBatchCount) : 0ULL;
    const std::uint64_t totalSamplingUsPerBatch =
        (totalBatchCount > 0) ? (totalSamplingTimeUs / totalBatchCount) : 0ULL;
    const std::uint64_t prefillSamplingUsPerBatch =
        (m_prefillBatchCount > 0) ? (m_prefillSamplingTimeUs / m_prefillBatchCount) : 0ULL;
    const std::uint64_t decodeSamplingUsPerBatch =
        (m_decodeBatchCount > 0) ? (m_decodeSamplingTimeUs / m_decodeBatchCount) : 0ULL;
    const std::uint64_t prefillTokensPerBatch =
        (m_prefillBatchCount > 0) ? (m_prefillTokens / m_prefillBatchCount) : 0ULL;
    const std::uint64_t prefillTouchedSlotsPerBatch =
        (m_prefillBatchCount > 0) ? (m_prefillTouchedSlots / m_prefillBatchCount) : 0ULL;
    const std::uint64_t prefillCompletedSlotsPerBatch =
        (m_prefillBatchCount > 0) ? (m_prefillCompletedSlots / m_prefillBatchCount) : 0ULL;
    const std::uint64_t prefillCarryOverSlotsPerBatch =
        (m_prefillBatchCount > 0) ? (m_prefillCarryOverSlots / m_prefillBatchCount) : 0ULL;
    const std::uint64_t prefillFirstTouchWaitUsAvg =
        (m_prefillFirstTouchCount > 0)
            ? (m_prefillFirstTouchWaitUs / m_prefillFirstTouchCount)
            : 0ULL;
    const std::uint64_t prefillAdmitWaitUsAvg =
        (m_prefillFirstTouchCount > 0)
            ? (m_prefillAdmitWaitUs / m_prefillFirstTouchCount)
            : 0ULL;

    RUNTIME_CORE_STC_INFO_LOG("[infer-sched] reportUs={} ({:.3f}s), submitted={}, completed={}, tokens={}, "
                     "submittedPerSec={:.2f}, completedPerSec={:.2f}, tokensPerSec={:.2f}, "
                     "batches={}, batchesPerSec={:.2f}, prefillBatches={}, decodeBatches={}, "
                     "queuedJobs={}, stagedJobs={}, cachedJobs={}, activeSlots={}/{}, kvTokensUsed={}/{}, "
                     "overflowRejects={}, queueFullRejects={}, prefillFails={}, decodeFails={}, "
                     "preemptions={}, deadlineExceeded={}, "
                     "kvUtilPct={}, avgCompletionPct={}, lastPrefillStepUs={}, lastDecodeStepUs={}, "
                     "llamaGpuUs={}, llamaGpuUsPerSec={:.0f}, llamaGpuUsPerBatch={}, "
                     "prefillGpuUs={}, prefillGpuUsPerBatch={}, decodeGpuUs={}, decodeGpuUsPerBatch={}, "
                     "samplingUs={}, samplingUsPerSec={:.0f}, samplingUsPerBatch={}, "
                     "prefillSamplingUs={}, prefillSamplingUsPerBatch={}, "
                     "decodeSamplingUs={}, decodeSamplingUsPerBatch={}, "
                     "prefillTokens={}, prefillTokensPerBatch={}, "
                     "prefillTouchedSlots={}, prefillTouchedSlotsPerBatch={}, "
                     "prefillCompletedSlots={}, prefillCompletedSlotsPerBatch={}, "
                     "prefillCarryOverSlots={}, prefillCarryOverSlotsPerBatch={}, "
                     "prefillFirstTouchJobs={}, prefillFirstTouchWaitUsAvg={}, "
                     "prefillFirstTouchWaitUsMax={}, prefillAdmitWaitUsAvg={}, "
                     "prefillAdmitWaitUsMax={}",
                     reportUs, reportSec,
                     m_submitted, m_completed, m_tokens,
                     static_cast<double>(m_submitted) * rateScale,
                     static_cast<double>(m_completed) * rateScale,
                     static_cast<double>(m_tokens) * rateScale,
                     totalBatchCount,
                     static_cast<double>(totalBatchCount) * rateScale,
                     m_prefillBatchCount,
                     m_decodeBatchCount,
                     QueuedJobCount(), m_stagedJobs.size(), m_cachedJobs.size(),
                     m_activeCount, m_maxSeqSlots,
                     m_kvTokensUsed, m_tokenCapacity,
                     m_overflowRejects, m_queueFullRejects, m_prefillFails,
                     m_decodeFails, m_preemptions, m_deadlineExceeded,
                     GetKvUtilizationPct(), GetAverageCompletionPct(),
                     m_lastPrefillStepUs,
                     m_lastDecodeStepUs,
                     totalGpuTimeUs,
                     static_cast<double>(totalGpuTimeUs) * rateScale,
                     totalGpuUsPerBatch,
                     m_prefillGpuTimeUs,
                     prefillGpuUsPerBatch,
                     m_decodeGpuTimeUs,
                     decodeGpuUsPerBatch,
                     totalSamplingTimeUs,
                     static_cast<double>(totalSamplingTimeUs) * rateScale,
                     totalSamplingUsPerBatch,
                     m_prefillSamplingTimeUs,
                     prefillSamplingUsPerBatch,
                     m_decodeSamplingTimeUs,
                     decodeSamplingUsPerBatch,
                     m_prefillTokens,
                     prefillTokensPerBatch,
                     m_prefillTouchedSlots,
                     prefillTouchedSlotsPerBatch,
                     m_prefillCompletedSlots,
                     prefillCompletedSlotsPerBatch,
                     m_prefillCarryOverSlots,
                     prefillCarryOverSlotsPerBatch,
                     m_prefillFirstTouchCount,
                     prefillFirstTouchWaitUsAvg,
                     m_prefillFirstTouchWaitUsMax,
                     prefillAdmitWaitUsAvg,
                     m_prefillAdmitWaitUsMax);
    m_submitted = 0;
    m_completed = 0;
    m_tokens = 0;
    m_prefillBatchCount = 0;
    m_decodeBatchCount = 0;
    m_overflowRejects = 0;
    m_queueFullRejects = 0;
    m_prefillFails = 0;
    m_decodeFails = 0;
    m_preemptions = 0;
    m_deadlineExceeded = 0;
    m_prefillGpuTimeUs = 0;
    m_decodeGpuTimeUs = 0;
    m_prefillSamplingTimeUs = 0;
    m_decodeSamplingTimeUs = 0;
    m_prefillTokens = 0;
    m_prefillTouchedSlots = 0;
    m_prefillCompletedSlots = 0;
    m_prefillCarryOverSlots = 0;
    m_prefillFirstTouchCount = 0;
    m_prefillFirstTouchWaitUs = 0;
    m_prefillFirstTouchWaitUsMax = 0;
    m_prefillAdmitWaitUs = 0;
    m_prefillAdmitWaitUsMax = 0;
}
