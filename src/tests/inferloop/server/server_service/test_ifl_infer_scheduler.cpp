// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <gtest/gtest.h>

#define private public
#include "inferloop/server/ifl_infer_scheduler.h"
#undef private

#include "runtime_core/dispatcher/dispatcher_center.h"
#include "runtime_core/outbound_message.h"

namespace
{
    using PendingJob = CIflInferScheduler::PendingJob;
    using SeqSlot = CIflInferScheduler::SeqSlot;

    class ResultSinkTask final : public runtime::TaskInterface
    {
    public:
        std::int32_t Init() noexcept override
        {
            return 0;
        }

        runtime::RES_TYPE Exit(runtime::EXIT_TASK_PARAM) noexcept override
        {
            return runtime::RES_TYPE::kTaskType;
        }

        std::int32_t PostMsg(runtime::Message* message) noexcept override
        {
            if (message != nullptr)
            {
                ++receivedCount;
                lastMsgType = message->getMsgType();
                if (message->getMsgType() == INFERLOOP::CGpuCompleteMsg::MSG_TYPE)
                {
                    ++completeCount;
                    decodedCompleteValid = (runtime::decodeMessage(lastCompleteMsg, message) == 0);
                }
                if (message->getMsgType() == INFERLOOP::CGpuFirstTokenMsg::MSG_TYPE)
                {
                    ++firstTokenCount;
                    decodedFirstTokenValid = (runtime::decodeMessage(lastFirstTokenMsg, message) == 0);
                }
                runtime::deleteMessage(message);
            }
            return 0;
        }

        static inline std::uint32_t receivedCount = 0U;
        static inline std::uint16_t lastMsgType = 0U;
        static inline std::uint32_t completeCount = 0U;
        static inline std::uint32_t firstTokenCount = 0U;
        static inline bool decodedCompleteValid = false;
        static inline bool decodedFirstTokenValid = false;
        static inline INFERLOOP::CGpuCompleteMsg lastCompleteMsg{};
        static inline INFERLOOP::CGpuFirstTokenMsg lastFirstTokenMsg{};
    };

    PendingJob MakeJob(const std::uint64_t requestId,
                       const std::uint32_t promptTokens,
                       const std::uint32_t maxNewTokens) noexcept
    {
        PendingJob job{};
        job.requestId = requestId;
        job.promptTokens = promptTokens;
        job.maxNewTokens = maxNewTokens;
        job.submitTsUs = 1U;
        return job;
    }

    std::unique_ptr<CIflActiveLlmBackend> MakeBackend(const bool hasModel,
                                                      const std::int32_t eogToken) noexcept
    {
        auto backend = std::make_unique<CIflActiveLlmBackend>();
        backend->m_hasModel = hasModel;
        backend->m_eogTokenId = eogToken;
        return backend;
    }

    ResultSinkTask* RegisterResultSink(const std::uint16_t taskType,
                                       const std::uint16_t taskID)
    {
        ResultSinkTask::receivedCount = 0U;
        ResultSinkTask::lastMsgType = 0U;
        ResultSinkTask::completeCount = 0U;
        ResultSinkTask::firstTokenCount = 0U;
        ResultSinkTask::decodedCompleteValid = false;
        ResultSinkTask::decodedFirstTokenValid = false;
        ResultSinkTask::lastCompleteMsg = {};
        ResultSinkTask::lastFirstTokenMsg = {};

        auto* task = new ResultSinkTask;
        if (task == nullptr)
        {
            return nullptr;
        }

        if (runtime::DispatcherCenter::Instance().RegisterTask(task, taskType, taskID, false) != 0)
        {
            delete task;
            return nullptr;
        }

        return task;
    }

    void UnregisterResultSink(const std::uint16_t taskType,
                              const std::uint16_t taskID,
                              ResultSinkTask* task)
    {
        runtime::TaskInterface* removed =
            runtime::DispatcherCenter::Instance().UnregisterTaskImmediate(taskType, taskID);
        EXPECT_EQ(removed, task);
        delete task;
    }
}

TEST(IflInferSchedulerTest, NormalizeAndStateHelpersCoverPureBranches)
{
    CIflInferScheduler scheduler;
    scheduler.m_kvBytesPerToken = 64U;

    PendingJob defaults{};
    EXPECT_EQ(CIflInferScheduler::NormalizePromptTokens(defaults), 256U);
    EXPECT_EQ(CIflInferScheduler::NormalizeMaxTokens(defaults), 16U);
    EXPECT_EQ(scheduler.NormalizeReservedTokens(defaults), 272U);

    PendingJob reserved = MakeJob(1U, 120U, 5U);
    reserved.reservedTokens = 100U;
    EXPECT_EQ(scheduler.NormalizeReservedTokens(reserved), 120U);

    PendingJob fromBytes = MakeJob(2U, 10U, 1U);
    fromBytes.reservedKvBytes = 700U;
    EXPECT_EQ(scheduler.NormalizeReservedTokens(fromBytes), 11U);

    PendingJob saturating = MakeJob(3U, 9U, 1U);
    saturating.reservedKvBytes = std::numeric_limits<std::uint64_t>::max();
    scheduler.m_kvBytesPerToken = 1U;
    EXPECT_EQ(scheduler.NormalizeReservedTokens(saturating),
              std::numeric_limits<std::uint32_t>::max());

    scheduler.m_tokenCapacity = 200U;
    scheduler.m_kvTokensUsed = 50U;
    scheduler.m_slots.resize(3);

    SeqSlot& prefillSlot = scheduler.m_slots[0];
    prefillSlot.active = true;
    prefillSlot.promptLen = 4U;
    prefillSlot.maxTokens = 8U;
    prefillSlot.generated = 0U;
    prefillSlot.prefillCursor = 1U;

    SeqSlot& decodeSlot = scheduler.m_slots[1];
    decodeSlot.active = true;
    decodeSlot.promptLen = 4U;
    decodeSlot.maxTokens = 4U;
    decodeSlot.generated = 4U;

    EXPECT_EQ(scheduler.GetKvUtilizationPct(), 25U);
    EXPECT_EQ(scheduler.GetAverageCompletionPct(), 50U);
    EXPECT_TRUE(scheduler.HasPendingPrefill());
    EXPECT_TRUE(scheduler.HasDecodeReadySlots());
}

TEST(IflInferSchedulerTest, DecodeReadinessAndEogDependOnBackendState)
{
    CIflInferScheduler scheduler;
    scheduler.m_slots.resize(1);

    EXPECT_FALSE(scheduler.CanRunDecode());
    EXPECT_FALSE(scheduler.IsEogToken(7));

    scheduler.m_activeCount = 1U;
    EXPECT_TRUE(scheduler.CanRunDecode());

    scheduler.m_llmBackend = MakeBackend(true, 17);
    EXPECT_FALSE(scheduler.CanRunDecode());
    EXPECT_TRUE(scheduler.IsEogToken(17));
    EXPECT_FALSE(scheduler.IsEogToken(18));

    scheduler.m_slots[0].active = true;
    scheduler.m_slots[0].generated = 1U;
    EXPECT_TRUE(scheduler.CanRunDecode());
}

TEST(IflInferSchedulerTest, SlotBookkeepingAndFreeSlotStackFollowSourceOrder)
{
    CIflInferScheduler scheduler;
    scheduler.m_maxSeqSlots = 3U;
    scheduler.m_slots.resize(3);
    scheduler.m_slots[0].active = true;
    scheduler.m_activeCount = 9U;
    scheduler.m_kvTokensUsed = 99U;
    scheduler.m_decodeActiveIdx = {0U, 1U};

    scheduler.InitializeSlotBookkeeping();

    EXPECT_EQ(scheduler.m_activeCount, 0U);
    EXPECT_EQ(scheduler.m_kvTokensUsed, 0U);
    EXPECT_FALSE(scheduler.m_slots[0].active);
    EXPECT_EQ(scheduler.m_freeSlotStack.size(), 3U);

    EXPECT_EQ(scheduler.AcquireFreeSlot(), 0U);
    EXPECT_EQ(scheduler.AcquireFreeSlot(), 1U);
    EXPECT_EQ(scheduler.AcquireFreeSlot(), 2U);
    EXPECT_EQ(scheduler.AcquireFreeSlot(), scheduler.SlotCount());

    scheduler.ReleaseFreeSlot(1U);
    EXPECT_EQ(scheduler.AcquireFreeSlot(), 1U);

    scheduler.ReleaseFreeSlot(9U);
    EXPECT_TRUE(scheduler.m_freeSlotStack.empty());
}

TEST(IflInferSchedulerTest, TryAdmitOneHandlesOverflowAdmissionAndNoVictimCase)
{
    constexpr std::uint16_t kSinkType = runtime::kUserTaskTypeBase;
    constexpr std::uint16_t kSinkID = 41U;
    ResultSinkTask* sink = RegisterResultSink(kSinkType, kSinkID);
    ASSERT_NE(sink, nullptr);

    CIflInferScheduler overflowScheduler;
    overflowScheduler.m_tokenCapacity = 8U;
    overflowScheduler.m_maxSeqSlots = 1U;
    overflowScheduler.m_slots.resize(1);
    overflowScheduler.InitializeSlotBookkeeping();

    PendingJob overflowJob = MakeJob(11U, 5U, 10U);
    overflowJob.srcServiceType = kSinkType;
    overflowJob.srcServiceId = kSinkID;
    EXPECT_TRUE(overflowScheduler.TryAdmitOne(overflowJob));
    EXPECT_EQ(overflowScheduler.m_overflowRejects, 1U);
    EXPECT_EQ(overflowScheduler.m_completed, 1U);
    EXPECT_EQ(overflowScheduler.m_activeCount, 0U);
    EXPECT_EQ(ResultSinkTask::receivedCount, 1U);

    CIflInferScheduler admitScheduler;
    admitScheduler.m_tokenCapacity = 32U;
    admitScheduler.m_maxSeqSlots = 1U;
    admitScheduler.m_slots.resize(1);
    admitScheduler.InitializeSlotBookkeeping();

    ASSERT_TRUE(admitScheduler.TryAdmitOne(MakeJob(12U, 10U, 4U)));
    EXPECT_EQ(admitScheduler.m_activeCount, 1U);
    EXPECT_EQ(admitScheduler.m_kvTokensUsed, 14U);
    EXPECT_TRUE(admitScheduler.m_slots[0].active);
    EXPECT_EQ(admitScheduler.m_slots[0].promptLen, 10U);
    EXPECT_EQ(admitScheduler.m_slots[0].maxTokens, 4U);
    EXPECT_EQ(admitScheduler.m_slots[0].reservedTokens, 14U);

    CIflInferScheduler stalledScheduler;
    stalledScheduler.m_tokenCapacity = 32U;
    stalledScheduler.m_maxSeqSlots = 1U;
    stalledScheduler.m_slots.resize(1);
    stalledScheduler.InitializeSlotBookkeeping();
    stalledScheduler.m_freeSlotStack.clear();

    EXPECT_FALSE(stalledScheduler.TryAdmitOne(MakeJob(13U, 4U, 2U)));

    UnregisterResultSink(kSinkType, kSinkID, sink);
}

TEST(IflInferSchedulerTest, EvictionCompletionAndResetReleaseResources)
{
    constexpr std::uint16_t kSinkType = runtime::kUserTaskTypeBase;
    constexpr std::uint16_t kSinkID = 42U;
    ResultSinkTask* sink = RegisterResultSink(kSinkType, kSinkID);
    ASSERT_NE(sink, nullptr);

    CIflInferScheduler scheduler;
    scheduler.m_maxSeqSlots = 3U;
    scheduler.m_maxCachedJobs = 5U;
    scheduler.m_slots.resize(3);
    scheduler.m_activeCount = 3U;

    SeqSlot& slot0 = scheduler.m_slots[0];
    slot0.active = true;
    slot0.promptLen = 4U;
    slot0.generated = 2U;
    slot0.maxTokens = 6U;
    slot0.admitTsUs = 30U;
    slot0.job = MakeJob(21U, 4U, 6U);
    slot0.job.srcServiceType = kSinkType;
    slot0.job.srcServiceId = kSinkID;

    SeqSlot& slot1 = scheduler.m_slots[1];
    slot1.active = true;
    slot1.promptLen = 5U;
    slot1.generated = 0U;
    slot1.maxTokens = 8U;
    slot1.admitTsUs = 10U;
    slot1.job = MakeJob(22U, 5U, 8U);
    slot1.job.srcServiceType = kSinkType;
    slot1.job.srcServiceId = kSinkID;

    SeqSlot& slot2 = scheduler.m_slots[2];
    slot2.active = true;
    slot2.promptLen = 7U;
    slot2.generated = 1U;
    slot2.maxTokens = 9U;
    slot2.admitTsUs = 20U;
    slot2.job = MakeJob(23U, 7U, 9U);
    slot2.job.srcServiceType = kSinkType;
    slot2.job.srcServiceId = kSinkID;

    scheduler.m_kvTokensUsed = slot0.KvTokensReserved()
        + slot1.KvTokensReserved()
        + slot2.KvTokensReserved();

    EXPECT_EQ(scheduler.EvictVictim(), 8U);
    EXPECT_EQ(scheduler.m_preemptions, 1U);
    EXPECT_EQ(scheduler.m_cachedJobs.size(), 1U);
    EXPECT_EQ(scheduler.m_cachedJobs.front().requestId, 23U);
    EXPECT_EQ(scheduler.m_activeCount, 2U);
    EXPECT_EQ(scheduler.m_kvTokensUsed, 11U);

    scheduler.CompleteSlot(0U, INFERLOOP::EN_STATUS_OK);
    EXPECT_EQ(scheduler.m_completed, 1U);
    EXPECT_EQ(scheduler.m_tokens, 2U);
    EXPECT_EQ(scheduler.m_activeCount, 1U);
    EXPECT_EQ(scheduler.m_kvTokensUsed, 5U);
    EXPECT_FALSE(scheduler.m_slots[0].active);

    scheduler.ResetAllSlots();
    EXPECT_EQ(scheduler.m_activeCount, 0U);
    EXPECT_EQ(scheduler.m_kvTokensUsed, 0U);
    EXPECT_FALSE(scheduler.m_slots[1].active);
    EXPECT_EQ(ResultSinkTask::receivedCount, 2U);

    UnregisterResultSink(kSinkType, kSinkID, sink);
}

TEST(IflInferSchedulerTest, SubmitAndTimeoutPathsUpdateCountersAndQueues)
{
    constexpr std::uint16_t kSinkType = runtime::kUserTaskTypeBase;
    constexpr std::uint16_t kSinkID = 43U;
    ResultSinkTask* sink = RegisterResultSink(kSinkType, kSinkID);
    ASSERT_NE(sink, nullptr);

    CIflInferScheduler scheduler;
    scheduler.m_maxCachedJobs = 1U;

    INFERLOOP::CGpuSubmitMsg first{};
    first.m_requestId = 31U;
    first.m_promptTokens = 9U;
    first.m_maxNewTokens = 2U;
    first.m_deadlineBudgetUs = 10U;
    scheduler.OnGpuSubmitMsg(first);

    EXPECT_EQ(scheduler.m_submitted, 1U);
    ASSERT_EQ(scheduler.m_stagedJobs.size(), 1U);
    EXPECT_EQ(scheduler.m_stagedJobs.front().requestId, 31U);
    EXPECT_GT(scheduler.m_stagedJobs.front().deadlineUs, 0U);

    INFERLOOP::CGpuSubmitMsg second{};
    second.m_requestId = 32U;
    second.m_srcServiceType = kSinkType;
    second.m_srcServiceId = kSinkID;
    scheduler.OnGpuSubmitMsg(second);

    EXPECT_EQ(scheduler.m_queueFullRejects, 1U);
    EXPECT_EQ(scheduler.m_completed, 1U);
    EXPECT_EQ(ResultSinkTask::receivedCount, 1U);

    scheduler.m_lastReportTsUs = 1U;
    scheduler.m_tokens = 5U;
    scheduler.m_prefillBatchCount = 1U;
    scheduler.m_decodeBatchCount = 1U;
    scheduler.m_prefillGpuTimeUs = 7U;
    scheduler.m_decodeGpuTimeUs = 9U;
    scheduler.m_prefillSamplingTimeUs = 3U;
    scheduler.m_decodeSamplingTimeUs = 4U;
    scheduler.m_preemptions = 2U;
    scheduler.m_deadlineExceeded = 1U;
    scheduler.OnTimeout(nullptr);

    EXPECT_EQ(scheduler.m_submitted, 0U);
    EXPECT_EQ(scheduler.m_completed, 0U);
    EXPECT_EQ(scheduler.m_tokens, 0U);
    EXPECT_EQ(scheduler.m_prefillBatchCount, 0U);
    EXPECT_EQ(scheduler.m_decodeBatchCount, 0U);
    EXPECT_EQ(scheduler.m_preemptions, 0U);
    EXPECT_EQ(scheduler.m_deadlineExceeded, 0U);

    UnregisterResultSink(kSinkType, kSinkID, sink);
}

TEST(IflInferSchedulerTest, EnforceDeadlinesExpiresStagedCachedAndActiveJobs)
{
    constexpr std::uint16_t kSinkType = runtime::kUserTaskTypeBase;
    constexpr std::uint16_t kSinkID = 44U;
    ResultSinkTask* sink = RegisterResultSink(kSinkType, kSinkID);
    ASSERT_NE(sink, nullptr);

    CIflInferScheduler scheduler;
    scheduler.m_maxSeqSlots = 2U;
    scheduler.m_maxCachedJobs = 4U;
    scheduler.m_slots.resize(2);
    scheduler.InitializeSlotBookkeeping();

    PendingJob expiredStaged = MakeJob(101U, 3U, 2U);
    expiredStaged.srcServiceType = kSinkType;
    expiredStaged.srcServiceId = kSinkID;
    expiredStaged.deadlineUs = 1U;
    scheduler.m_stagedJobs.push_back(expiredStaged);

    PendingJob liveStaged = MakeJob(102U, 4U, 2U);
    liveStaged.srcServiceType = kSinkType;
    liveStaged.srcServiceId = kSinkID;
    liveStaged.deadlineUs = std::numeric_limits<std::uint64_t>::max();
    scheduler.m_stagedJobs.push_back(liveStaged);

    PendingJob expiredCached = MakeJob(103U, 5U, 3U);
    expiredCached.srcServiceType = kSinkType;
    expiredCached.srcServiceId = kSinkID;
    expiredCached.deadlineUs = 1U;
    expiredCached.ttftUs = 77U;
    scheduler.m_cachedJobs.push_back(expiredCached);

    SeqSlot& activeSlot = scheduler.m_slots[0];
    activeSlot.active = true;
    activeSlot.promptLen = 6U;
    activeSlot.maxTokens = 4U;
    activeSlot.generated = 2U;
    activeSlot.ttftUs = 88U;
    activeSlot.deadlineUs = 1U;
    activeSlot.admitTsUs = 9U;
    activeSlot.job = MakeJob(104U, 6U, 4U);
    activeSlot.job.srcServiceType = kSinkType;
    activeSlot.job.srcServiceId = kSinkID;

    scheduler.m_activeCount = 1U;
    scheduler.m_kvTokensUsed = activeSlot.KvTokensReserved();

    EXPECT_EQ(scheduler.EnforceDeadlines(), 3U);
    EXPECT_EQ(scheduler.m_deadlineExceeded, 3U);
    EXPECT_EQ(scheduler.m_completed, 3U);
    EXPECT_EQ(scheduler.m_tokens, 2U);
    EXPECT_EQ(ResultSinkTask::receivedCount, 3U);
    ASSERT_EQ(scheduler.m_stagedJobs.size(), 1U);
    EXPECT_EQ(scheduler.m_stagedJobs.front().requestId, 102U);
    EXPECT_TRUE(scheduler.m_cachedJobs.empty());
    EXPECT_FALSE(scheduler.m_slots[0].active);
    EXPECT_EQ(scheduler.m_activeCount, 0U);
    EXPECT_EQ(scheduler.m_kvTokensUsed, 0U);

    UnregisterResultSink(kSinkType, kSinkID, sink);
}

TEST(IflInferSchedulerTest, EvictVictimFallsBackToOldestActiveWhenNoDecodeReadySlotExists)
{
    constexpr std::uint16_t kSinkType = runtime::kUserTaskTypeBase;
    constexpr std::uint16_t kSinkID = 45U;
    ResultSinkTask* sink = RegisterResultSink(kSinkType, kSinkID);
    ASSERT_NE(sink, nullptr);

    CIflInferScheduler scheduler;
    scheduler.m_maxSeqSlots = 2U;
    scheduler.m_maxCachedJobs = 3U;
    scheduler.m_slots.resize(2);

    SeqSlot& oldest = scheduler.m_slots[0];
    oldest.active = true;
    oldest.promptLen = 5U;
    oldest.generated = 0U;
    oldest.admitTsUs = 10U;
    oldest.job = MakeJob(201U, 5U, 3U);
    oldest.job.srcServiceType = kSinkType;
    oldest.job.srcServiceId = kSinkID;

    SeqSlot& newer = scheduler.m_slots[1];
    newer.active = true;
    newer.promptLen = 7U;
    newer.generated = 0U;
    newer.admitTsUs = 20U;
    newer.job = MakeJob(202U, 7U, 4U);
    newer.job.srcServiceType = kSinkType;
    newer.job.srcServiceId = kSinkID;

    scheduler.m_activeCount = 2U;
    scheduler.m_kvTokensUsed = oldest.KvTokensReserved() + newer.KvTokensReserved();

    EXPECT_EQ(scheduler.EvictVictim(), 5U);
    ASSERT_EQ(scheduler.m_cachedJobs.size(), 1U);
    EXPECT_EQ(scheduler.m_cachedJobs.front().requestId, 201U);
    EXPECT_EQ(scheduler.m_preemptions, 1U);
    EXPECT_EQ(scheduler.m_completed, 0U);
    EXPECT_EQ(ResultSinkTask::receivedCount, 0U);
    EXPECT_FALSE(scheduler.m_slots[0].active);
    EXPECT_TRUE(scheduler.m_slots[1].active);
    EXPECT_EQ(scheduler.m_activeCount, 1U);
    EXPECT_EQ(scheduler.m_kvTokensUsed, 7U);

    UnregisterResultSink(kSinkType, kSinkID, sink);
}

TEST(IflInferSchedulerTest, EvictSlotRequeuesWhenCacheHasCapacityAndCompletesWhenCacheIsFull)
{
    constexpr std::uint16_t kSinkType = runtime::kUserTaskTypeBase;
    constexpr std::uint16_t kSinkID = 46U;
    ResultSinkTask* sink = RegisterResultSink(kSinkType, kSinkID);
    ASSERT_NE(sink, nullptr);

    {
        CIflInferScheduler scheduler;
        scheduler.m_maxSeqSlots = 1U;
        scheduler.m_maxCachedJobs = 2U;
        scheduler.m_slots.resize(1);

        SeqSlot& slot = scheduler.m_slots[0];
        slot.active = true;
        slot.promptLen = 6U;
        slot.generated = 3U;
        slot.ttftUs = 123U;
        slot.admitTsUs = 10U;
        slot.job = MakeJob(301U, 6U, 4U);
        slot.job.srcServiceType = kSinkType;
        slot.job.srcServiceId = kSinkID;

        scheduler.m_activeCount = 1U;
        scheduler.m_kvTokensUsed = slot.KvTokensReserved();

        scheduler.EvictSlot(0U);

        ASSERT_EQ(scheduler.m_cachedJobs.size(), 1U);
        EXPECT_EQ(scheduler.m_cachedJobs.front().requestId, 301U);
        EXPECT_EQ(scheduler.m_cachedJobs.front().ttftUs, 123U);
        EXPECT_EQ(scheduler.m_preemptions, 1U);
        EXPECT_EQ(scheduler.m_completed, 0U);
        EXPECT_EQ(ResultSinkTask::receivedCount, 0U);
        EXPECT_FALSE(scheduler.m_slots[0].active);
        EXPECT_EQ(scheduler.m_activeCount, 0U);
        EXPECT_EQ(scheduler.m_kvTokensUsed, 0U);
    }

    {
        CIflInferScheduler scheduler;
        scheduler.m_maxSeqSlots = 1U;
        scheduler.m_maxCachedJobs = 1U;
        scheduler.m_slots.resize(1);
        scheduler.m_cachedJobs.push_back(MakeJob(399U, 1U, 1U));

        SeqSlot& slot = scheduler.m_slots[0];
        slot.active = true;
        slot.promptLen = 4U;
        slot.generated = 2U;
        slot.ttftUs = 55U;
        slot.admitTsUs = 11U;
        slot.job = MakeJob(302U, 4U, 2U);
        slot.job.srcServiceType = kSinkType;
        slot.job.srcServiceId = kSinkID;

        scheduler.m_activeCount = 1U;
        scheduler.m_kvTokensUsed = slot.KvTokensReserved();

        scheduler.EvictSlot(0U);

        ASSERT_EQ(scheduler.m_cachedJobs.size(), 1U);
        EXPECT_EQ(scheduler.m_cachedJobs.front().requestId, 399U);
        EXPECT_EQ(scheduler.m_preemptions, 1U);
        EXPECT_EQ(scheduler.m_completed, 1U);
        EXPECT_EQ(ResultSinkTask::receivedCount, 1U);
        EXPECT_FALSE(scheduler.m_slots[0].active);
        EXPECT_EQ(scheduler.m_activeCount, 0U);
        EXPECT_EQ(scheduler.m_kvTokensUsed, 0U);
    }

    UnregisterResultSink(kSinkType, kSinkID, sink);
}

TEST(IflInferSchedulerTest, AdmitStagedJobsPrefersCachedJobsBeforeStagedJobs)
{
    CIflInferScheduler scheduler;
    scheduler.m_tokenCapacity = 32U;
    scheduler.m_maxSeqSlots = 1U;
    scheduler.m_slots.resize(1);
    scheduler.InitializeSlotBookkeeping();

    PendingJob cached = MakeJob(401U, 5U, 2U);
    PendingJob staged = MakeJob(402U, 7U, 3U);
    scheduler.m_cachedJobs.push_back(cached);
    scheduler.m_stagedJobs.push_back(staged);

    EXPECT_EQ(scheduler.AdmitStagedJobs(), 1U);
    EXPECT_EQ(scheduler.m_activeCount, 1U);
    ASSERT_EQ(scheduler.m_cachedJobs.size(), 1U);
    EXPECT_EQ(scheduler.m_cachedJobs.front().requestId, 401U);
    EXPECT_TRUE(scheduler.m_stagedJobs.empty());
    EXPECT_TRUE(scheduler.m_slots[0].active);
    EXPECT_EQ(scheduler.m_slots[0].job.requestId, 402U);
    EXPECT_EQ(scheduler.m_slots[0].promptLen, 7U);
}

TEST(IflInferSchedulerTest, AdmitStagedJobsKeepsQueuedJobsWhenNoSlotCanBeFreed)
{
    CIflInferScheduler scheduler;
    scheduler.m_tokenCapacity = 64U;
    scheduler.m_maxSeqSlots = 1U;
    scheduler.m_slots.resize(1);
    scheduler.InitializeSlotBookkeeping();
    scheduler.m_freeSlotStack.clear();

    scheduler.m_stagedJobs.push_back(MakeJob(501U, 4U, 2U));
    scheduler.m_cachedJobs.push_back(MakeJob(502U, 6U, 1U));

    EXPECT_EQ(scheduler.AdmitStagedJobs(), 2U);
    EXPECT_EQ(scheduler.m_activeCount, 0U);
    ASSERT_EQ(scheduler.m_cachedJobs.size(), 1U);
    ASSERT_EQ(scheduler.m_stagedJobs.size(), 1U);
    EXPECT_EQ(scheduler.m_cachedJobs.front().requestId, 502U);
    EXPECT_EQ(scheduler.m_stagedJobs.front().requestId, 501U);
    EXPECT_FALSE(scheduler.m_slots[0].active);
}

TEST(IflInferSchedulerTest, TryAdmitOnePreservesExplicitReservedTokensForKvAccounting)
{
    CIflInferScheduler scheduler;
    scheduler.m_tokenCapacity = 64U;
    scheduler.m_maxSeqSlots = 1U;
    scheduler.m_slots.resize(1);
    scheduler.InitializeSlotBookkeeping();

    PendingJob reserved = MakeJob(601U, 5U, 2U);
    reserved.reservedTokens = 20U;

    ASSERT_TRUE(scheduler.TryAdmitOne(reserved));
    ASSERT_TRUE(scheduler.m_slots[0].active);
    EXPECT_EQ(scheduler.m_slots[0].reservedTokens, 20U);
    EXPECT_EQ(scheduler.m_slots[0].KvTokensReserved(), 20U);
    EXPECT_EQ(scheduler.m_kvTokensUsed, 20U);
}

TEST(IflInferSchedulerTest, FinalizeSlotNoOpForInactiveSlotAndCountsTokensForDirectCompletion)
{
    constexpr std::uint16_t kSinkType = runtime::kUserTaskTypeBase;
    constexpr std::uint16_t kSinkID = 47U;
    ResultSinkTask* sink = RegisterResultSink(kSinkType, kSinkID);
    ASSERT_NE(sink, nullptr);

    CIflInferScheduler scheduler;
    scheduler.m_maxSeqSlots = 1U;
    scheduler.m_slots.resize(1);
    scheduler.InitializeSlotBookkeeping();

    scheduler.FinalizeSlot(0U, INFERLOOP::EN_STATUS_OK, false, true, true);
    EXPECT_EQ(scheduler.m_completed, 0U);
    EXPECT_EQ(scheduler.m_tokens, 0U);
    EXPECT_EQ(scheduler.m_preemptions, 0U);
    EXPECT_EQ(ResultSinkTask::receivedCount, 0U);

    scheduler.m_freeSlotStack.clear();
    SeqSlot& slot = scheduler.m_slots[0];
    slot.active = true;
    slot.promptLen = 3U;
    slot.generated = 4U;
    slot.ttftUs = 66U;
    slot.admitTsUs = 12U;
    slot.job = MakeJob(602U, 3U, 4U);
    slot.job.srcServiceType = kSinkType;
    slot.job.srcServiceId = kSinkID;

    scheduler.m_activeCount = 1U;
    scheduler.m_kvTokensUsed = slot.KvTokensReserved();

    scheduler.FinalizeSlot(0U, INFERLOOP::EN_STATUS_OK, false, true, true);

    EXPECT_EQ(scheduler.m_completed, 1U);
    EXPECT_EQ(scheduler.m_tokens, 4U);
    EXPECT_EQ(scheduler.m_preemptions, 1U);
    EXPECT_EQ(ResultSinkTask::receivedCount, 1U);
    EXPECT_FALSE(scheduler.m_slots[0].active);
    EXPECT_EQ(scheduler.m_activeCount, 0U);
    EXPECT_EQ(scheduler.m_kvTokensUsed, 0U);
    ASSERT_EQ(scheduler.m_freeSlotStack.size(), 1U);
    EXPECT_EQ(scheduler.m_freeSlotStack.back(), 0U);

    UnregisterResultSink(kSinkType, kSinkID, sink);
}

TEST(IflInferSchedulerTest, OnGpuSubmitMsgPreservesExplicitReservationFields)
{
    CIflInferScheduler scheduler;
    scheduler.m_maxCachedJobs = 4U;

    INFERLOOP::CGpuSubmitMsg msg{};
    msg.m_requestId = 701U;
    msg.m_promptTokens = 13U;
    msg.m_maxNewTokens = 9U;
    msg.m_submitTsUs = 1234U;
    msg.m_reservedTokens = 55U;
    msg.m_reservedKvBytes = 7777U;
    msg.m_srcServiceType = 91U;
    msg.m_srcServiceId = 12U;
    msg.m_deadlineBudgetUs = 0U;

    scheduler.OnGpuSubmitMsg(msg);

    ASSERT_EQ(scheduler.m_stagedJobs.size(), 1U);
    const PendingJob& staged = scheduler.m_stagedJobs.front();
    EXPECT_EQ(staged.requestId, 701U);
    EXPECT_EQ(staged.promptTokens, 13U);
    EXPECT_EQ(staged.maxNewTokens, 9U);
    EXPECT_GT(staged.submitTsUs, 0U);
    EXPECT_EQ(staged.reservedTokens, 55U);
    EXPECT_EQ(staged.reservedKvBytes, 7777U);
    EXPECT_EQ(staged.srcServiceType, 91U);
    EXPECT_EQ(staged.srcServiceId, 12U);
    EXPECT_EQ(staged.deadlineUs, 0U);
}

TEST(IflInferSchedulerTest, OnGpuSubmitMsgQueueFullResultPreservesSystemLoadSnapshot)
{
    constexpr std::uint16_t kSinkType = runtime::kUserTaskTypeBase;
    constexpr std::uint16_t kSinkID = 48U;
    ResultSinkTask* sink = RegisterResultSink(kSinkType, kSinkID);
    ASSERT_NE(sink, nullptr);

    CIflInferScheduler scheduler;
    scheduler.m_maxSeqSlots = 2U;
    scheduler.m_maxCachedJobs = 1U;
    scheduler.m_stagedJobs.push_back(MakeJob(800U, 2U, 1U));

    INFERLOOP::CGpuSubmitMsg msg{};
    msg.m_requestId = 801U;
    msg.m_srcServiceType = kSinkType;
    msg.m_srcServiceId = kSinkID;
    scheduler.OnGpuSubmitMsg(msg);

    EXPECT_EQ(scheduler.m_queueFullRejects, 1U);
    EXPECT_EQ(scheduler.m_completed, 1U);
    ASSERT_EQ(scheduler.m_stagedJobs.size(), 1U);
    EXPECT_EQ(scheduler.m_stagedJobs.front().requestId, 800U);
    ASSERT_TRUE(ResultSinkTask::decodedCompleteValid);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_requestId, 801U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_statusCode, INFERLOOP::EN_STATUS_QUEUE_FULL);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_tokenCount, 0U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_queueSlotsRemaining, 0U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_totalTaskCapacity, 3U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_totalTasksInSystem, 1U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_activeCount, 0U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_queuedCount, 1U);

    UnregisterResultSink(kSinkType, kSinkID, sink);
}

TEST(IflInferSchedulerTest, TryAdmitOneOverflowRejectResultPreservesRejectedSnapshot)
{
    constexpr std::uint16_t kSinkType = runtime::kUserTaskTypeBase;
    constexpr std::uint16_t kSinkID = 49U;
    ResultSinkTask* sink = RegisterResultSink(kSinkType, kSinkID);
    ASSERT_NE(sink, nullptr);

    CIflInferScheduler scheduler;
    scheduler.m_tokenCapacity = 8U;
    scheduler.m_maxSeqSlots = 1U;
    scheduler.m_maxCachedJobs = 4U;
    scheduler.m_slots.resize(1);
    scheduler.InitializeSlotBookkeeping();

    PendingJob overflowJob = MakeJob(811U, 5U, 10U);
    overflowJob.srcServiceType = kSinkType;
    overflowJob.srcServiceId = kSinkID;

    EXPECT_TRUE(scheduler.TryAdmitOne(overflowJob));
    EXPECT_EQ(scheduler.m_overflowRejects, 1U);
    EXPECT_EQ(scheduler.m_completed, 1U);
    ASSERT_TRUE(ResultSinkTask::decodedCompleteValid);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_requestId, 811U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_statusCode, INFERLOOP::EN_STATUS_KV_OVERFLOW_REJECT);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_queueSlotsRemaining, 4U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_totalTaskCapacity, 5U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_totalTasksInSystem, 0U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_activeCount, 0U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_queuedCount, 0U);

    UnregisterResultSink(kSinkType, kSinkID, sink);
}

TEST(IflInferSchedulerTest, CompleteSlotResultReportsRemainingQueuedWork)
{
    constexpr std::uint16_t kSinkType = runtime::kUserTaskTypeBase;
    constexpr std::uint16_t kSinkID = 50U;
    ResultSinkTask* sink = RegisterResultSink(kSinkType, kSinkID);
    ASSERT_NE(sink, nullptr);

    CIflInferScheduler scheduler;
    scheduler.m_maxSeqSlots = 1U;
    scheduler.m_maxCachedJobs = 4U;
    scheduler.m_slots.resize(1);
    scheduler.InitializeSlotBookkeeping();
    scheduler.m_stagedJobs.push_back(MakeJob(821U, 2U, 1U));
    scheduler.m_cachedJobs.push_back(MakeJob(822U, 3U, 1U));

    scheduler.m_freeSlotStack.clear();
    SeqSlot& slot = scheduler.m_slots[0];
    slot.active = true;
    slot.promptLen = 5U;
    slot.maxTokens = 9U;
    slot.generated = 3U;
    slot.ttftUs = 22U;
    slot.admitTsUs = 11U;
    slot.job = MakeJob(823U, 5U, 9U);
    slot.job.srcServiceType = kSinkType;
    slot.job.srcServiceId = kSinkID;

    scheduler.m_activeCount = 1U;
    scheduler.m_kvTokensUsed = slot.KvTokensReserved();

    scheduler.CompleteSlot(0U, INFERLOOP::EN_STATUS_OK);

    EXPECT_EQ(scheduler.m_completed, 1U);
    EXPECT_EQ(scheduler.m_tokens, 3U);
    ASSERT_TRUE(ResultSinkTask::decodedCompleteValid);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_requestId, 823U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_statusCode, INFERLOOP::EN_STATUS_OK);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_ttftUs, 22U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_tokenCount, 3U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_totalTaskCapacity, 5U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_totalTasksInSystem, 2U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_activeCount, 1U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_queuedCount, 2U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_queueSlotsRemaining, 2U);
    EXPECT_FALSE(scheduler.m_slots[0].active);
    EXPECT_EQ(scheduler.m_activeCount, 0U);

    UnregisterResultSink(kSinkType, kSinkID, sink);
}

TEST(IflInferSchedulerTest, PrefillOneBatchMockPathEmitsFirstTokenAndCompletesSingleTokenRequest)
{
    constexpr std::uint16_t kSinkType = runtime::kUserTaskTypeBase;
    constexpr std::uint16_t kSinkID = 51U;
    ResultSinkTask* sink = RegisterResultSink(kSinkType, kSinkID);
    ASSERT_NE(sink, nullptr);

    CIflInferScheduler scheduler;
    scheduler.m_maxSeqSlots = 1U;
    scheduler.m_maxCachedJobs = 2U;
    scheduler.m_slots.resize(1);
    scheduler.InitializeSlotBookkeeping();
    scheduler.m_llmBackend = MakeBackend(false, -1);
    scheduler.m_llmBackend->m_batchLimit = 8U;
    scheduler.m_llmBackend->m_uBatchLimit = 2U;
    scheduler.m_vocabSize = 0;

    scheduler.m_freeSlotStack.clear();
    SeqSlot& slot = scheduler.m_slots[0];
    slot.Admit(MakeJob(901U, 3U, 1U), 3U, 1U, 0U, 11U);
    slot.job.srcServiceType = kSinkType;
    slot.job.srcServiceId = kSinkID;

    scheduler.m_activeCount = 1U;
    scheduler.m_kvTokensUsed = slot.KvTokensReserved();

    EXPECT_TRUE(scheduler.PrefillOneBatch());
    EXPECT_EQ(scheduler.m_prefillBatchCount, 1U);
    EXPECT_EQ(scheduler.m_prefillTokens, 3U);
    EXPECT_EQ(scheduler.m_prefillTouchedSlots, 1U);
    EXPECT_EQ(scheduler.m_prefillCompletedSlots, 1U);
    EXPECT_EQ(scheduler.m_completed, 1U);
    EXPECT_EQ(scheduler.m_tokens, 1U);
    EXPECT_EQ(scheduler.m_activeCount, 0U);
    EXPECT_EQ(scheduler.m_kvTokensUsed, 0U);
    EXPECT_EQ(scheduler.m_lastPrefillStepUs, 30U);
    EXPECT_EQ(ResultSinkTask::receivedCount, 2U);
    EXPECT_EQ(ResultSinkTask::firstTokenCount, 1U);
    EXPECT_EQ(ResultSinkTask::completeCount, 1U);
    ASSERT_TRUE(ResultSinkTask::decodedFirstTokenValid);
    EXPECT_EQ(ResultSinkTask::lastFirstTokenMsg.m_requestId, 901U);
    EXPECT_EQ(ResultSinkTask::lastFirstTokenMsg.m_srcServiceType, kSinkType);
    EXPECT_EQ(ResultSinkTask::lastFirstTokenMsg.m_srcServiceId, kSinkID);
    ASSERT_TRUE(ResultSinkTask::decodedCompleteValid);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_requestId, 901U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_statusCode, INFERLOOP::EN_STATUS_OK);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_tokenCount, 1U);
    EXPECT_GT(ResultSinkTask::lastCompleteMsg.m_ttftUs, 0U);
    EXPECT_FALSE(scheduler.m_slots[0].active);

    UnregisterResultSink(kSinkType, kSinkID, sink);
}

TEST(IflInferSchedulerTest, RunDecodeStepMockPathCompletesSlotAtMaxTokens)
{
    constexpr std::uint16_t kSinkType = runtime::kUserTaskTypeBase;
    constexpr std::uint16_t kSinkID = 52U;
    ResultSinkTask* sink = RegisterResultSink(kSinkType, kSinkID);
    ASSERT_NE(sink, nullptr);

    CIflInferScheduler scheduler;
    scheduler.m_tokenCapacity = 8U;
    scheduler.m_maxSeqSlots = 1U;
    scheduler.m_maxCachedJobs = 3U;
    scheduler.m_slots.resize(1);
    scheduler.InitializeSlotBookkeeping();
    scheduler.m_llmBackend = MakeBackend(false, -1);
    scheduler.m_vocabSize = 0;

    scheduler.m_freeSlotStack.clear();
    SeqSlot& slot = scheduler.m_slots[0];
    slot.Admit(MakeJob(902U, 3U, 2U), 3U, 2U, 0U, 12U);
    slot.job.srcServiceType = kSinkType;
    slot.job.srcServiceId = kSinkID;
    slot.prefillCursor = slot.promptLen;
    slot.lastToken = 123;
    slot.generated = 1U;
    slot.ttftUs = 77U;

    scheduler.m_activeCount = 1U;
    scheduler.m_kvTokensUsed = slot.KvTokensReserved();

    EXPECT_TRUE(scheduler.RunDecodeStep());
    EXPECT_EQ(scheduler.m_decodeBatchCount, 1U);
    EXPECT_EQ(scheduler.m_decodeTokensGenerated, 1U);
    EXPECT_EQ(scheduler.m_lastDecodeStepUs, 5U);
    EXPECT_EQ(scheduler.m_completed, 1U);
    EXPECT_EQ(scheduler.m_tokens, 2U);
    EXPECT_EQ(scheduler.m_activeCount, 0U);
    EXPECT_EQ(scheduler.m_kvTokensUsed, 0U);
    EXPECT_EQ(ResultSinkTask::firstTokenCount, 0U);
    EXPECT_EQ(ResultSinkTask::completeCount, 1U);
    ASSERT_TRUE(ResultSinkTask::decodedCompleteValid);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_requestId, 902U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_statusCode, INFERLOOP::EN_STATUS_OK);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_ttftUs, 77U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_tokenCount, 2U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_lastDecodeStepUs, 5U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_totalTaskCapacity, 4U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_totalTasksInSystem, 0U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_activeCount, 1U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_queuedCount, 0U);
    EXPECT_FALSE(scheduler.m_slots[0].active);

    UnregisterResultSink(kSinkType, kSinkID, sink);
}

TEST(IflInferSchedulerTest, OnIdleDrainsPostedSubmitAndCompletesMockRequest)
{
    constexpr std::uint16_t kSinkType = runtime::kUserTaskTypeBase;
    constexpr std::uint16_t kSinkID = 53U;
    ResultSinkTask* sink = RegisterResultSink(kSinkType, kSinkID);
    ASSERT_NE(sink, nullptr);

    CIflInferScheduler scheduler;
    scheduler.m_maxSeqSlots = 1U;
    scheduler.m_maxCachedJobs = 2U;
    scheduler.m_slots.resize(1);
    scheduler.InitializeSlotBookkeeping();
    scheduler.m_llmBackend = MakeBackend(false, -1);
    scheduler.m_llmBackend->m_batchLimit = 8U;
    scheduler.m_llmBackend->m_uBatchLimit = 2U;
    scheduler.m_vocabSize = 0;

    INFERLOOP::CGpuSubmitMsg submit{};
    submit.m_requestId = 903U;
    submit.m_promptTokens = 2U;
    submit.m_maxNewTokens = 1U;
    submit.m_srcServiceType = kSinkType;
    submit.m_srcServiceId = kSinkID;

    runtime::Message* posted = runtime::prepareMessage(submit);
    ASSERT_NE(posted, nullptr);
    ASSERT_EQ(scheduler.PostMsg(posted), 0);

    scheduler.OnIdle();

    EXPECT_EQ(scheduler.m_submitted, 1U);
    EXPECT_EQ(scheduler.m_prefillBatchCount, 1U);
    EXPECT_EQ(scheduler.m_completed, 1U);
    EXPECT_EQ(scheduler.m_activeCount, 0U);
    EXPECT_TRUE(scheduler.m_stagedJobs.empty());
    EXPECT_TRUE(scheduler.m_cachedJobs.empty());
    EXPECT_EQ(ResultSinkTask::firstTokenCount, 1U);
    EXPECT_EQ(ResultSinkTask::completeCount, 1U);
    ASSERT_TRUE(ResultSinkTask::decodedFirstTokenValid);
    EXPECT_EQ(ResultSinkTask::lastFirstTokenMsg.m_requestId, 903U);
    ASSERT_TRUE(ResultSinkTask::decodedCompleteValid);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_requestId, 903U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_statusCode, INFERLOOP::EN_STATUS_OK);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_tokenCount, 1U);
    EXPECT_EQ(ResultSinkTask::lastCompleteMsg.m_totalTasksInSystem, 0U);

    UnregisterResultSink(kSinkType, kSinkID, sink);
}
