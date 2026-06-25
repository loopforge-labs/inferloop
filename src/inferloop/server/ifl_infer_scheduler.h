// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <algorithm>
#include <deque>
#include <list>
#include <memory>
#include <utility>
#include <vector>

#include "runtime_core/reactor/service_reactor.h"
#include "runtime_core/timer/task_timer_handler.h"

#include "common/ifl_inferloop_id_def.h"
#include "common/ifl_inferloop_msg_def.h"
#include "ifl_active_backend.h"

class CIflInferScheduler final : public runtime::ServiceReactor
{
    using CTimerHandler = runtime::TaskTimerHandler<CIflInferScheduler>;

public:
    static constexpr std::uint16_t EN_SERVICE_TYPE = INFERLOOP::INFER_SCHEDULER_TYPE;
    static constexpr std::uint32_t DEFAULT_TOKEN_CAPACITY = 32768U;
    static constexpr std::uint64_t DEFAULT_KV_BYTES_PER_TOKEN = 65536ULL;
    static constexpr std::uint32_t FALLBACK_MAX_SEQ_SLOTS = 4096U;
    static constexpr std::uint32_t FALLBACK_MAX_CACHED_JOBS = 256U;
    static constexpr std::uint32_t MIN_TOKENS_PER_SEQ = 2048U;

    CIflInferScheduler();

    std::int32_t OnInit() noexcept override;
    std::int32_t OnExit() noexcept override;

    typename runtime::ServiceReactor::ChannelHandler* AllocateChannelServiceHandler() noexcept override;
    void getSubMsgTypeList(std::list<std::uint16_t>& msgTypeList) noexcept override;
    void processMessage(runtime::Message* message) noexcept;

    [[nodiscard]] std::uint32_t GetTokenCapacity() const noexcept;
    [[nodiscard]] std::uint64_t GetKvBytesPerToken() const noexcept;
    [[nodiscard]] std::uint32_t GetRemainingTokens() const noexcept;
    [[nodiscard]] std::int32_t GetBoundDeviceId() const noexcept;
    [[nodiscard]] std::uint64_t GetLastDecodeStepUs() const noexcept;
    [[nodiscard]] std::uint32_t GetActiveJobCount() const noexcept;
    [[nodiscard]] std::uint32_t GetTotalTaskCount() const noexcept;
    [[nodiscard]] std::uint32_t GetMaxTotalTasks() const noexcept;
    [[nodiscard]] std::uint32_t GetCachedJobCount() const noexcept;
    [[nodiscard]] std::uint32_t GetMaxCachedJobs() const noexcept;

    void OnGpuSubmitMsg(INFERLOOP::CGpuSubmitMsg& msg) noexcept;
    void OnIdle() noexcept;
    void OnTimeout(CTimerHandler* pTimerHandler);

private:
    struct PendingJob {
        std::uint64_t requestId;
        std::uint32_t maxNewTokens;
        std::uint32_t promptTokens;
        std::uint64_t submitTsUs;
        std::uint64_t ttftUs{0};
        std::uint64_t reservedKvBytes;
        std::uint32_t reservedTokens{0};
        std::uint16_t srcServiceType;
        std::uint16_t srcServiceId;
        std::uint64_t deadlineUs{0};
    };

    struct SeqSlot {
        PendingJob    job{};
        std::uint32_t promptLen{0};
        std::uint32_t maxTokens{0};
        std::uint32_t reservedTokens{0};
        std::uint32_t generated{0};
        std::uint32_t prefillCursor{0};
        std::uint64_t ttftUs{0};
        std::uint64_t admitTsUs{0};
        std::uint64_t firstPrefillTsUs{0};
        std::uint64_t deadlineUs{0};
        std::int32_t  lastToken{0};
        bool          active{false};

        [[nodiscard]] bool IsPrefillPhase() const noexcept
        {
            return active && generated == 0;
        }

        [[nodiscard]] bool NeedsPrefill() const noexcept
        {
            return IsPrefillPhase() && prefillCursor < promptLen;
        }

        [[nodiscard]] bool IsDecodeReady() const noexcept
        {
            return active && generated > 0;
        }

        [[nodiscard]] std::uint32_t KvTokensReserved() const noexcept
        {
            if (reservedTokens > 0U)
            {
                return reservedTokens;
            }

            return promptLen + generated;
        }

        [[nodiscard]] std::uint32_t CompletionPct() const noexcept
        {
            if (!active)
            {
                return 0U;
            }

            const std::uint32_t denom = (maxTokens > 0) ? maxTokens : 1U;
            return std::min<std::uint32_t>(
                100U,
                static_cast<std::uint32_t>(
                    (100ULL * static_cast<std::uint64_t>(generated)) / denom));
        }

        void Admit(PendingJob&& pendingJob,
                   const std::uint32_t normalizedPromptLen,
                   const std::uint32_t normalizedMaxTokens,
                   const std::uint32_t normalizedReservedTokens,
                   const std::uint64_t admitTsUsNow) noexcept
        {
            job           = std::move(pendingJob);
            promptLen     = normalizedPromptLen;
            maxTokens     = normalizedMaxTokens;
            reservedTokens =
                (normalizedReservedTokens > 0U)
                    ? std::max(normalizedReservedTokens, normalizedPromptLen)
                    : 0U;
            generated     = 0;
            prefillCursor = 0;
            ttftUs        = job.ttftUs;
            admitTsUs     = admitTsUsNow;
            firstPrefillTsUs = 0;
            deadlineUs    = job.deadlineUs;
            lastToken     = 0;
            active        = true;
        }

        void Reset() noexcept
        {
            *this = SeqSlot{};
        }
    };

    [[nodiscard]] std::uint32_t SlotCount() const noexcept { return m_maxSeqSlots; }
    [[nodiscard]] std::uint32_t QueuedJobCount() const noexcept
    {
        return static_cast<std::uint32_t>(m_stagedJobs.size() + m_cachedJobs.size());
    }
    [[nodiscard]] bool HasFreeSlot() const noexcept { return !m_freeSlotStack.empty(); }
    [[nodiscard]] bool HasFreeTokens(std::uint32_t need) const noexcept
    {
        return m_kvTokensUsed + need <= m_tokenCapacity;
    }

    [[nodiscard]] static std::uint32_t NormalizePromptTokens(const PendingJob& job) noexcept;
    [[nodiscard]] static std::uint32_t NormalizeMaxTokens(const PendingJob& job) noexcept;
    [[nodiscard]] std::uint32_t NormalizeReservedTokens(const PendingJob& job) const noexcept;
    [[nodiscard]] std::uint32_t GetKvUtilizationPct() const noexcept;
    [[nodiscard]] std::uint32_t GetAverageCompletionPct() const noexcept;
    [[nodiscard]] bool HasPendingPrefill() const noexcept;
    [[nodiscard]] bool HasDecodeReadySlots() const noexcept;
    [[nodiscard]] bool CanRunDecode() const noexcept;
    [[nodiscard]] bool IsEogToken(std::int32_t token) const noexcept;
    void InitializeSlotBookkeeping() noexcept;
    [[nodiscard]] std::uint32_t AcquireFreeSlot() noexcept;
    void ReleaseFreeSlot(std::uint32_t slotIdx) noexcept;

    void RunContinuousBatch() noexcept;
    void RunContinuousBatchIfIdle(bool allowDrainNewRequests = true) noexcept;
    void TraceBatchFunction(const char* event, const char* func,
                            std::uint64_t roundId) const noexcept;
    [[nodiscard]] std::uint32_t AdmitStagedJobs() noexcept;
    std::uint32_t EnforceDeadlines() noexcept;
    bool TryAdmitOne(PendingJob job) noexcept;
    std::uint32_t EvictVictim() noexcept;
    [[nodiscard]] bool PrefillOneBatch() noexcept;
    [[nodiscard]] bool RunDecodeStep() noexcept;
    void DrainNewRequests() noexcept;
    void FinalizeSlot(std::uint32_t slotIdx, std::int32_t status,
                      bool requeueToCache, bool countGeneratedTokens,
                      bool countPreemption) noexcept;
    void CompleteSlot(std::uint32_t slotIdx, std::int32_t status) noexcept;
    void EvictSlot(std::uint32_t slotIdx) noexcept;
    void ResetAllSlots() noexcept;
    void SendResult(const PendingJob& job, std::int32_t status,
                    std::uint64_t ttftUs, std::uint64_t e2eUs,
                    std::uint32_t tokenCount) noexcept;

    std::string m_modelPath;
    std::unique_ptr<CIflActiveLlmBackend> m_llmBackend;
    std::int32_t m_vocabSize{0};
    std::uint32_t m_tokenCapacity{DEFAULT_TOKEN_CAPACITY};
    std::int32_t m_boundDeviceId{-1};
    std::uint64_t m_kvBytesPerToken{DEFAULT_KV_BYTES_PER_TOKEN};
    std::uint64_t m_deviceFreeBytes{0};
    std::uint64_t m_deviceTotalBytes{0};
    std::uint32_t m_maxSeqSlots{FALLBACK_MAX_SEQ_SLOTS};
    std::uint32_t m_maxCachedJobs{FALLBACK_MAX_CACHED_JOBS};

    std::deque<PendingJob> m_stagedJobs;
    std::deque<PendingJob> m_cachedJobs;
    std::vector<SeqSlot> m_slots;
    std::vector<std::uint32_t> m_freeSlotStack;
    std::vector<std::uint32_t> m_decodeActiveIdx;
    std::uint32_t m_activeCount{0};
    std::uint32_t m_kvTokensUsed{0};
    std::uint64_t m_lastPrefillStepUs{0};
    std::uint64_t m_lastDecodeStepUs{0};

    CTimerHandler m_reportTimer;

    std::uint64_t m_submitted{0};
    std::uint64_t m_completed{0};
    std::uint64_t m_tokens{0};
    std::uint64_t m_decodeTokensGenerated{0};
    std::uint64_t m_prefillBatchCount{0};
    std::uint64_t m_decodeBatchCount{0};
    std::uint64_t m_overflowRejects{0};
    std::uint64_t m_queueFullRejects{0};
    std::uint64_t m_prefillFails{0};
    std::uint64_t m_decodeFails{0};
    std::uint64_t m_preemptions{0};
    std::uint64_t m_deadlineExceeded{0};
    std::uint64_t m_prefillGpuTimeUs{0};
    std::uint64_t m_decodeGpuTimeUs{0};
    std::uint64_t m_prefillSamplingTimeUs{0};
    std::uint64_t m_decodeSamplingTimeUs{0};
    std::uint64_t m_prefillTokens{0};
    std::uint64_t m_prefillTouchedSlots{0};
    std::uint64_t m_prefillCompletedSlots{0};
    std::uint64_t m_prefillCarryOverSlots{0};
    std::uint64_t m_prefillFirstTouchCount{0};
    std::uint64_t m_prefillFirstTouchWaitUs{0};
    std::uint64_t m_prefillFirstTouchWaitUsMax{0};
    std::uint64_t m_prefillAdmitWaitUs{0};
    std::uint64_t m_prefillAdmitWaitUsMax{0};
    std::uint64_t m_lastReportTsUs{0};
    bool m_batchTraceEnabled{false};
    bool m_batchRunning{false};
    bool m_allowBatchDrainNewRequests{true};
    std::uint64_t m_batchTraceCurrentRoundId{0};
    std::uint64_t m_batchTraceNextRoundId{1};
};
