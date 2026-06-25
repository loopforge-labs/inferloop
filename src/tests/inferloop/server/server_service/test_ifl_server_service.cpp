// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <algorithm>
#include <list>
#include <sys/socket.h>
#include <vector>

#include <gtest/gtest.h>

#define private public
#include "inferloop/server/ifl_infer_scheduler.h"
#include "inferloop/server/ifl_server_service.h"
#undef private

#include "runtime_core/dispatcher/dispatcher_center.h"
#include "runtime_core/message_encoding/decode_context.h"
#include "runtime_core/outbound_message.h"
#include "runtime_core/protocol/gateway/gateway_service_msg.h"

namespace
{
    class MessageSinkTask final : public runtime::TaskInterface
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
                if (message->getMsgType() == INFERLOOP::CGpuSubmitMsg::MSG_TYPE)
                {
                    decodedSubmitValid = (runtime::decodeMessage(lastSubmitMsg, message) == 0);
                }
                runtime::deleteMessage(message);
            }
            return 0;
        }

        static inline std::uint32_t receivedCount = 0U;
        static inline std::uint16_t lastMsgType = 0U;
        static inline bool decodedSubmitValid = false;
        static inline INFERLOOP::CGpuSubmitMsg lastSubmitMsg{};
    };

    bool Contains(const std::list<std::uint16_t>& values, const std::uint16_t needle)
    {
        return std::find(values.begin(), values.end(), needle) != values.end();
    }

    MessageSinkTask* RegisterMessageSink(const std::uint16_t taskType,
                                         const std::uint16_t taskID)
    {
        MessageSinkTask::receivedCount = 0U;
        MessageSinkTask::lastMsgType = 0U;
        MessageSinkTask::decodedSubmitValid = false;
        MessageSinkTask::lastSubmitMsg = {};

        auto* task = new MessageSinkTask;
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

    void UnregisterMessageSink(const std::uint16_t taskType,
                               const std::uint16_t taskID,
                               MessageSinkTask* task)
    {
        runtime::TaskInterface* removed =
            runtime::DispatcherCenter::Instance().UnregisterTaskImmediate(taskType, taskID);
        EXPECT_EQ(removed, task);
        delete task;
    }

    std::vector<char> BuildGatewayFrame(INFERLOOP::CInferReqMsg& req,
                                        const std::uint16_t msgType,
                                        const std::size_t bodyLenOverride = static_cast<std::size_t>(-1))
    {
        runtime::Message* message = runtime::prepareMessage(req);
        EXPECT_NE(message, nullptr);

        const std::size_t bodyLen =
            (bodyLenOverride == static_cast<std::size_t>(-1))
                ? message->getMsgBodyLen()
                : bodyLenOverride;
        std::vector<char> frame(runtime::GatewayProtServiceMsg::K_MESSAGE_HEAD_SIZE + bodyLen, '\0');
        runtime::GatewayProtServiceMsg header(bodyLen, msgType);
        header.encode(frame.data());

        if (message != nullptr && bodyLen > 0U)
        {
            const std::size_t copyLen = std::min<std::size_t>(bodyLen, message->getMsgBodyLen());
            std::memcpy(frame.data() + runtime::GatewayProtServiceMsg::K_MESSAGE_HEAD_SIZE,
                        message->getMsgBodyPtr(),
                        copyLen);
            runtime::deleteMessage(message);
        }

        return frame;
    }

    template <typename TMessage>
    bool ReadGatewayFrame(const int fd, TMessage& decoded, const std::uint16_t expectedMsgType)
    {
        char buffer[256]{};
        const ssize_t received = ::recv(fd, buffer, sizeof(buffer), 0);
        EXPECT_GT(received, 0);
        if (received <= 0)
        {
            return false;
        }

        runtime::GatewayProtServiceMsg header;
        runtime::SMessageParseResult parseResult{};
        EXPECT_TRUE(runtime::GatewayParseHeaderAndCheckSize(
            buffer,
            static_cast<std::size_t>(received),
            header,
            parseResult));
        EXPECT_EQ(header.getMsgType(), expectedMsgType);
        if (header.getMsgType() != expectedMsgType)
        {
            return false;
        }

        runtime::DecodeContext context(
            buffer + runtime::GatewayProtServiceMsg::K_MESSAGE_HEAD_SIZE,
            header.getMsgLength());
        return decoded.template decodeValue<runtime::NetItemDecoder>(context) == 0;
    }

    bool ReadServerCreditFrame(const int fd, INFERLOOP::CServerCreditMsg& credit)
    {
        return ReadGatewayFrame(fd, credit, INFERLOOP::CServerCreditMsg::MSG_TYPE);
    }
}

TEST(IflServerServiceTest, SubscribedMessageTypesContainInferloopMessages)
{
    CIflServerService service;
    std::list<std::uint16_t> msgTypes;

    service.getSubMsgTypeList(msgTypes);

    EXPECT_TRUE(Contains(msgTypes, INFERLOOP::CGpuCompleteMsg::MSG_TYPE));
    EXPECT_TRUE(Contains(msgTypes, INFERLOOP::CGpuFirstTokenMsg::MSG_TYPE));
}

TEST(IflServerServiceTest, ResolveCudaServiceFindsRegisteredScheduler)
{
    CIflServerService service;
    service.setTaskID(9U);

    auto* scheduler = new CIflInferScheduler;
    ASSERT_NE(scheduler, nullptr);
    ASSERT_EQ(runtime::DispatcherCenter::Instance().RegisterTask(
                  scheduler,
                  INFERLOOP::INFER_SCHEDULER_TYPE,
                  9U,
                  false),
              0);

    EXPECT_TRUE(service.ResolveCudaService());
    EXPECT_EQ(service.m_pCudaService, scheduler);

    runtime::TaskInterface* unregistered =
        runtime::DispatcherCenter::Instance().UnregisterTaskImmediate(
            INFERLOOP::INFER_SCHEDULER_TYPE,
            9U);
    EXPECT_EQ(unregistered, scheduler);
    delete scheduler;
}

TEST(IflServerServiceTest, EnsureQueueCapacityRejectsZeroBudgetAndAcceptsResolvedBudget)
{
    CIflServerService service;

    CIflInferScheduler zeroBudgetScheduler;
    zeroBudgetScheduler.m_maxSeqSlots = 4U;
    zeroBudgetScheduler.m_maxCachedJobs = 0U;
    service.m_pCudaService = &zeroBudgetScheduler;
    EXPECT_FALSE(service.EnsureQueueCapacity());
    EXPECT_FALSE(service.m_budgetInitialized);

    CIflInferScheduler readyScheduler;
    readyScheduler.m_boundDeviceId = 3;
    readyScheduler.m_maxSeqSlots = 6U;
    readyScheduler.m_maxCachedJobs = 8U;
    service.m_pCudaService = &readyScheduler;
    service.m_queueCapacityResolved = false;
    EXPECT_TRUE(service.EnsureQueueCapacity());
    EXPECT_TRUE(service.m_budgetInitialized);
    EXPECT_TRUE(service.m_queueCapacityResolved);
    EXPECT_EQ(service.m_boundDeviceId, 3);
    EXPECT_EQ(service.m_maxQueueSlots, 8U);
    EXPECT_EQ(service.m_maxTotalTasks, 14U);
}

TEST(IflServerServiceTest, OnGatewayMsgWithoutResolvedBudgetReturnsFailureToNullHandlerSafely)
{
    CIflServerService service;
    INFERLOOP::CInferReqMsg req;
    req.m_requestId = 41U;

    EXPECT_EQ(service.OnGatewayMsg(req, nullptr), 0);
    EXPECT_EQ(service.m_rx, 1U);
    EXPECT_TRUE(service.m_inflightHandlers.empty());
}

TEST(IflServerServiceTest, OnGatewayMsgDispatchesToSchedulerWhenBudgetIsReady)
{
    constexpr std::uint16_t kSchedulerTaskID = 66U;
    MessageSinkTask* sink =
        RegisterMessageSink(INFERLOOP::INFER_SCHEDULER_TYPE, kSchedulerTaskID);
    ASSERT_NE(sink, nullptr);

    CIflServerService service;
    service.setTaskID(kSchedulerTaskID);
    service.m_budgetInitialized = true;

    INFERLOOP::CInferReqMsg req;
    req.m_requestId = 42U;
    req.m_promptTokens = 12U;
    req.m_maxNewTokens = 3U;

    EXPECT_EQ(service.OnGatewayMsg(req, nullptr), 0);
    EXPECT_EQ(service.m_rx, 1U);
    EXPECT_EQ(service.m_dispatches, 1U);
    ASSERT_EQ(service.m_inflightHandlers.size(), 1U);
    EXPECT_TRUE(service.m_inflightHandlers.contains(req.m_requestId));
    EXPECT_EQ(MessageSinkTask::receivedCount, 1U);
    EXPECT_EQ(MessageSinkTask::lastMsgType, INFERLOOP::CGpuSubmitMsg::MSG_TYPE);

    UnregisterMessageSink(INFERLOOP::INFER_SCHEDULER_TYPE, kSchedulerTaskID, sink);
}

TEST(IflServerServiceTest, OnGatewayMsgNormalizesPromptAndKvReservationForSchedulerSubmit)
{
    constexpr std::uint16_t kSchedulerTaskID = 67U;
    MessageSinkTask* sink =
        RegisterMessageSink(INFERLOOP::INFER_SCHEDULER_TYPE, kSchedulerTaskID);
    ASSERT_NE(sink, nullptr);

    CIflInferScheduler scheduler;
    scheduler.m_kvBytesPerToken = 64U;

    CIflServerService service;
    service.setTaskID(kSchedulerTaskID);
    service.m_budgetInitialized = true;
    service.m_pCudaService = &scheduler;

    INFERLOOP::CInferReqMsg req;
    req.m_requestId = 420U;
    req.m_submitTsUs = 123456U;
    req.m_deadlineBudgetUs = 999U;

    EXPECT_EQ(service.OnGatewayMsg(req, nullptr), 0);
    ASSERT_TRUE(MessageSinkTask::decodedSubmitValid);
    EXPECT_EQ(MessageSinkTask::lastSubmitMsg.m_requestId, 420U);
    EXPECT_EQ(MessageSinkTask::lastSubmitMsg.m_promptTokens, 256U);
    EXPECT_EQ(MessageSinkTask::lastSubmitMsg.m_maxNewTokens, 128U);
    EXPECT_EQ(MessageSinkTask::lastSubmitMsg.m_submitTsUs, 123456U);
    EXPECT_EQ(MessageSinkTask::lastSubmitMsg.m_reservedTokens, 384U);
    EXPECT_EQ(MessageSinkTask::lastSubmitMsg.m_reservedKvBytes, 384U * 64U);
    EXPECT_EQ(MessageSinkTask::lastSubmitMsg.m_srcServiceType, CIflServerService::EN_SERVICE_TYPE);
    EXPECT_EQ(MessageSinkTask::lastSubmitMsg.m_srcServiceId, kSchedulerTaskID);
    EXPECT_EQ(MessageSinkTask::lastSubmitMsg.m_deadlineBudgetUs, 999U);

    UnregisterMessageSink(INFERLOOP::INFER_SCHEDULER_TYPE, kSchedulerTaskID, sink);
}

TEST(IflServerServiceTest, OnGatewayMsgPreservesExplicitPromptAndMaxTokensWithoutCudaBudget)
{
    constexpr std::uint16_t kSchedulerTaskID = 68U;
    MessageSinkTask* sink =
        RegisterMessageSink(INFERLOOP::INFER_SCHEDULER_TYPE, kSchedulerTaskID);
    ASSERT_NE(sink, nullptr);

    CIflServerService service;
    service.setTaskID(kSchedulerTaskID);
    service.m_budgetInitialized = true;

    INFERLOOP::CInferReqMsg req;
    req.m_requestId = 421U;
    req.m_promptTokens = 4U;
    req.m_maxNewTokens = 6U;

    EXPECT_EQ(service.OnGatewayMsg(req, nullptr), 0);
    ASSERT_TRUE(MessageSinkTask::decodedSubmitValid);
    EXPECT_EQ(MessageSinkTask::lastSubmitMsg.m_requestId, 421U);
    EXPECT_EQ(MessageSinkTask::lastSubmitMsg.m_promptTokens, 4U);
    EXPECT_EQ(MessageSinkTask::lastSubmitMsg.m_maxNewTokens, 6U);
    EXPECT_GT(MessageSinkTask::lastSubmitMsg.m_submitTsUs, 0U);
    EXPECT_EQ(MessageSinkTask::lastSubmitMsg.m_reservedTokens, 10U);
    EXPECT_EQ(MessageSinkTask::lastSubmitMsg.m_reservedKvBytes, 0U);
    EXPECT_EQ(MessageSinkTask::lastSubmitMsg.m_srcServiceType, CIflServerService::EN_SERVICE_TYPE);
    EXPECT_EQ(MessageSinkTask::lastSubmitMsg.m_srcServiceId, kSchedulerTaskID);

    UnregisterMessageSink(INFERLOOP::INFER_SCHEDULER_TYPE, kSchedulerTaskID, sink);
}

TEST(IflServerServiceTest, EnsureQueueCapacityShortCircuitsWhenBudgetAlreadyInitialized)
{
    CIflServerService service;
    service.m_budgetInitialized = true;
    service.m_queueCapacityResolved = false;
    service.m_pCudaService = nullptr;

    EXPECT_TRUE(service.EnsureQueueCapacity());
    EXPECT_FALSE(service.m_queueCapacityResolved);
    EXPECT_EQ(service.m_pCudaService, nullptr);
}

TEST(IflServerServiceTest, SendBootstrapCreditUsesSchedulerSnapshotFields)
{
    int sockets[2]{-1, -1};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM, 0, sockets), 0);

    CIflServerService service;
    auto* handler =
        new runtime::CIflChannelServerServiceHandler<CIflServerService>(
            service,
            sockets[0],
            12U);
    ASSERT_NE(handler, nullptr);

    CIflInferScheduler scheduler;
    scheduler.m_maxSeqSlots = 6U;
    scheduler.m_maxCachedJobs = 8U;
    scheduler.m_lastDecodeStepUs = 321U;
    scheduler.m_activeCount = 2U;
    scheduler.m_cachedJobs.push_back({});
    scheduler.m_cachedJobs.push_back({});
    scheduler.m_cachedJobs.push_back({});
    scheduler.m_stagedJobs.push_back({});

    service.m_budgetInitialized = true;
    service.m_pCudaService = &scheduler;
    service.m_maxQueueSlots = 8U;
    service.m_maxTotalTasks = 14U;

    service.SendBootstrapCredit(handler);

    INFERLOOP::CServerCreditMsg credit{};
    ASSERT_TRUE(ReadServerCreditFrame(sockets[1], credit));
    EXPECT_EQ(credit.m_maxQueueSlots, 8U);
    EXPECT_EQ(credit.m_queueSlotsRemaining, 5U);
    EXPECT_EQ(credit.m_totalTaskCapacity, 14U);
    EXPECT_EQ(credit.m_totalTasksInSystem, 6U);
    EXPECT_EQ(credit.m_lastDecodeStepUs, 321U);
    EXPECT_EQ(credit.m_activeCount, 2U);
    EXPECT_EQ(credit.m_queuedCount, 3U);

    runtime::socket::CloseSocket(sockets[0], runtime::socket::CloseMode::Immediate);
    runtime::socket::CloseSocket(sockets[1], runtime::socket::CloseMode::Immediate);
    handler->setHandle(RUNTIME_CORE_INVALID_HANDLE);
    delete handler;
}

TEST(IflServerServiceTest, BroadcastBootstrapCreditSendsToAllTrackedHandlers)
{
    int firstPair[2]{-1, -1};
    int secondPair[2]{-1, -1};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM, 0, firstPair), 0);
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM, 0, secondPair), 0);

    CIflServerService service;
    auto* first =
        new runtime::CIflChannelServerServiceHandler<CIflServerService>(
            service,
            firstPair[0],
            21U);
    auto* second =
        new runtime::CIflChannelServerServiceHandler<CIflServerService>(
            service,
            secondPair[0],
            22U);
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);

    CIflInferScheduler scheduler;
    scheduler.m_maxSeqSlots = 4U;
    scheduler.m_maxCachedJobs = 7U;
    scheduler.m_lastDecodeStepUs = 77U;
    scheduler.m_activeCount = 1U;
    scheduler.m_cachedJobs.push_back({});

    service.m_budgetInitialized = true;
    service.m_pCudaService = &scheduler;
    service.m_maxQueueSlots = 7U;
    service.m_maxTotalTasks = 11U;
    service.m_upHandlers.insert(first);
    service.m_upHandlers.insert(second);

    service.BroadcastBootstrapCredit();

    INFERLOOP::CServerCreditMsg firstCredit{};
    INFERLOOP::CServerCreditMsg secondCredit{};
    ASSERT_TRUE(ReadServerCreditFrame(firstPair[1], firstCredit));
    ASSERT_TRUE(ReadServerCreditFrame(secondPair[1], secondCredit));

    EXPECT_EQ(firstCredit.m_maxQueueSlots, 7U);
    EXPECT_EQ(firstCredit.m_queueSlotsRemaining, 6U);
    EXPECT_EQ(firstCredit.m_totalTaskCapacity, 11U);
    EXPECT_EQ(firstCredit.m_totalTasksInSystem, 2U);
    EXPECT_EQ(firstCredit.m_lastDecodeStepUs, 77U);
    EXPECT_EQ(firstCredit.m_activeCount, 1U);
    EXPECT_EQ(firstCredit.m_queuedCount, 1U);

    EXPECT_EQ(secondCredit.m_maxQueueSlots, firstCredit.m_maxQueueSlots);
    EXPECT_EQ(secondCredit.m_queueSlotsRemaining, firstCredit.m_queueSlotsRemaining);
    EXPECT_EQ(secondCredit.m_totalTaskCapacity, firstCredit.m_totalTaskCapacity);
    EXPECT_EQ(secondCredit.m_totalTasksInSystem, firstCredit.m_totalTasksInSystem);
    EXPECT_EQ(secondCredit.m_lastDecodeStepUs, firstCredit.m_lastDecodeStepUs);
    EXPECT_EQ(secondCredit.m_activeCount, firstCredit.m_activeCount);
    EXPECT_EQ(secondCredit.m_queuedCount, firstCredit.m_queuedCount);

    runtime::socket::CloseSocket(firstPair[0], runtime::socket::CloseMode::Immediate);
    runtime::socket::CloseSocket(firstPair[1], runtime::socket::CloseMode::Immediate);
    runtime::socket::CloseSocket(secondPair[0], runtime::socket::CloseMode::Immediate);
    runtime::socket::CloseSocket(secondPair[1], runtime::socket::CloseMode::Immediate);
    first->setHandle(RUNTIME_CORE_INVALID_HANDLE);
    second->setHandle(RUNTIME_CORE_INVALID_HANDLE);
    delete first;
    delete second;
}

TEST(IflServerServiceTest, SendImmediateFailureReturnsResponseWithSchedulerSnapshot)
{
    int sockets[2]{-1, -1};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM, 0, sockets), 0);

    CIflServerService service;
    auto* handler =
        new runtime::CIflChannelServerServiceHandler<CIflServerService>(
            service,
            sockets[0],
            31U);
    ASSERT_NE(handler, nullptr);

    CIflInferScheduler scheduler;
    scheduler.m_maxSeqSlots = 3U;
    scheduler.m_maxCachedJobs = 6U;
    scheduler.m_lastDecodeStepUs = 444U;
    scheduler.m_activeCount = 2U;
    scheduler.m_cachedJobs.push_back({});
    scheduler.m_cachedJobs.push_back({});
    scheduler.m_stagedJobs.push_back({});

    service.m_pCudaService = &scheduler;

    service.SendImmediateFailure(501U, 987654U, handler, INFERLOOP::EN_STATUS_QUEUE_FULL);

    INFERLOOP::CInferRspMsg rsp{};
    ASSERT_TRUE(ReadGatewayFrame(sockets[1], rsp, INFERLOOP::CInferRspMsg::MSG_TYPE));
    EXPECT_EQ(rsp.m_requestId, 501U);
    EXPECT_EQ(rsp.m_statusCode, INFERLOOP::EN_STATUS_QUEUE_FULL);
    EXPECT_EQ(rsp.m_admitTsUs, 987654U);
    EXPECT_EQ(rsp.m_ttftUs, 0U);
    EXPECT_EQ(rsp.m_e2eUs, 0U);
    EXPECT_EQ(rsp.m_queueSlotsRemaining, 4U);
    EXPECT_EQ(rsp.m_totalTaskCapacity, 9U);
    EXPECT_EQ(rsp.m_totalTasksInSystem, 5U);
    EXPECT_EQ(rsp.m_lastDecodeStepUs, 444U);
    EXPECT_EQ(rsp.m_activeCount, 2U);
    EXPECT_EQ(rsp.m_queuedCount, 2U);

    runtime::socket::CloseSocket(sockets[0], runtime::socket::CloseMode::Immediate);
    runtime::socket::CloseSocket(sockets[1], runtime::socket::CloseMode::Immediate);
    handler->setHandle(RUNTIME_CORE_INVALID_HANDLE);
    delete handler;
}

TEST(IflServerServiceTest, OnGatewayMsgDoesNotTrackInflightWhenSchedulerDispatchFails)
{
    CIflServerService service;
    service.setTaskID(69U);
    service.m_budgetInitialized = true;

    INFERLOOP::CInferReqMsg req;
    req.m_requestId = 422U;
    req.m_promptTokens = 8U;
    req.m_maxNewTokens = 2U;

    EXPECT_EQ(service.OnGatewayMsg(req, nullptr), 0);
    EXPECT_EQ(service.m_rx, 1U);
    EXPECT_EQ(service.m_dispatches, 0U);
    EXPECT_TRUE(service.m_inflightHandlers.empty());
}

TEST(IflServerServiceTest, GpuCallbacksHandleMissingAndNullHandlers)
{
    CIflServerService service;

    INFERLOOP::CGpuCompleteMsg missing{};
    missing.m_requestId = 51U;
    service.OnGpuCompleteMsg(missing);
    EXPECT_EQ(service.m_completed, 0U);

    service.m_inflightHandlers[52U] = {nullptr, 1234U};
    INFERLOOP::CGpuCompleteMsg complete{};
    complete.m_requestId = 52U;
    complete.m_statusCode = INFERLOOP::EN_STATUS_OK;
    service.OnGpuCompleteMsg(complete);
    EXPECT_EQ(service.m_completed, 1U);
    EXPECT_TRUE(service.m_inflightHandlers.empty());

    service.m_inflightHandlers[53U] = {nullptr, 5678U};
    INFERLOOP::CGpuFirstTokenMsg firstToken{};
    firstToken.m_requestId = 53U;
    service.OnGpuFirstTokenMsg(firstToken);
    EXPECT_EQ(service.m_inflightHandlers.size(), 1U);

    firstToken.m_requestId = 99U;
    service.OnGpuFirstTokenMsg(firstToken);
    EXPECT_EQ(service.m_inflightHandlers.size(), 1U);
}

TEST(IflServerServiceTest, GpuCallbacksEmitTokenAndCompletionFramesForConnectedHandler)
{
    int sockets[2]{-1, -1};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM, 0, sockets), 0);

    CIflServerService service;
    auto* handler =
        new runtime::CIflChannelServerServiceHandler<CIflServerService>(
            service,
            sockets[0],
            32U);
    ASSERT_NE(handler, nullptr);

    service.m_inflightHandlers[701U] = {handler, 13579U};

    INFERLOOP::CGpuFirstTokenMsg firstToken{};
    firstToken.m_requestId = 701U;
    service.OnGpuFirstTokenMsg(firstToken);

    INFERLOOP::CTokenMsg token{};
    ASSERT_TRUE(ReadGatewayFrame(sockets[1], token, INFERLOOP::CTokenMsg::MSG_TYPE));
    EXPECT_EQ(token.m_requestId, 701U);
    EXPECT_EQ(token.m_isLast, 0);
    EXPECT_EQ(token.m_ttftUs, 0U);
    EXPECT_TRUE(token.m_tokenText.empty());
    ASSERT_TRUE(service.m_inflightHandlers.contains(701U));

    INFERLOOP::CGpuCompleteMsg complete{};
    complete.m_requestId = 701U;
    complete.m_statusCode = INFERLOOP::EN_STATUS_OK;
    complete.m_ttftUs = 22U;
    complete.m_e2eUs = 55U;
    complete.m_tokenCount = 9U;
    complete.m_itlUs = 7U;
    complete.m_lastDecodeStepUs = 99U;
    complete.m_queueSlotsRemaining = 4U;
    complete.m_totalTaskCapacity = 11U;
    complete.m_totalTasksInSystem = 3U;
    complete.m_activeCount = 1U;
    complete.m_queuedCount = 2U;
    service.OnGpuCompleteMsg(complete);

    INFERLOOP::CInferRspMsg rsp{};
    ASSERT_TRUE(ReadGatewayFrame(sockets[1], rsp, INFERLOOP::CInferRspMsg::MSG_TYPE));
    EXPECT_EQ(rsp.m_requestId, 701U);
    EXPECT_EQ(rsp.m_statusCode, INFERLOOP::EN_STATUS_OK);
    EXPECT_EQ(rsp.m_admitTsUs, 13579U);
    EXPECT_EQ(rsp.m_ttftUs, 22U);
    EXPECT_EQ(rsp.m_e2eUs, 55U);
    EXPECT_EQ(rsp.m_tokenCount, 9U);
    EXPECT_EQ(rsp.m_itlUs, 7U);
    EXPECT_EQ(rsp.m_lastDecodeStepUs, 99U);
    EXPECT_EQ(rsp.m_queueSlotsRemaining, 4U);
    EXPECT_EQ(rsp.m_totalTaskCapacity, 11U);
    EXPECT_EQ(rsp.m_totalTasksInSystem, 3U);
    EXPECT_EQ(rsp.m_activeCount, 1U);
    EXPECT_EQ(rsp.m_queuedCount, 2U);
    EXPECT_FALSE(service.m_inflightHandlers.contains(701U));
    EXPECT_EQ(service.m_completed, 1U);

    runtime::socket::CloseSocket(sockets[0], runtime::socket::CloseMode::Immediate);
    runtime::socket::CloseSocket(sockets[1], runtime::socket::CloseMode::Immediate);
    handler->setHandle(RUNTIME_CORE_INVALID_HANDLE);
    delete handler;
}

TEST(IflServerServiceTest, ProcessMessageRoutesGpuMessagesAndTimeoutResetsCounters)
{
    CIflServerService service;
    service.m_inflightHandlers[61U] = {nullptr, 222U};

    INFERLOOP::CGpuCompleteMsg complete{};
    complete.m_requestId = 61U;
    runtime::Message* completeMessage = runtime::prepareMessage(complete);
    ASSERT_NE(completeMessage, nullptr);
    service.processMessage(completeMessage);
    runtime::deleteMessage(completeMessage);

    EXPECT_EQ(service.m_completed, 1U);
    EXPECT_TRUE(service.m_inflightHandlers.empty());

    INFERLOOP::CGpuFirstTokenMsg firstToken{};
    firstToken.m_requestId = 62U;
    runtime::Message* firstTokenMessage = runtime::prepareMessage(firstToken);
    ASSERT_NE(firstTokenMessage, nullptr);
    service.processMessage(firstTokenMessage);
    runtime::deleteMessage(firstTokenMessage);

    service.processMessage(nullptr);

    service.m_rx = 7U;
    service.m_dispatches = 3U;
    service.OnTimeout(nullptr);
    EXPECT_EQ(service.m_rx, 0U);
    EXPECT_EQ(service.m_completed, 0U);
    EXPECT_EQ(service.m_dispatches, 0U);
}

TEST(IflServerServiceTest, ProcessMessageIgnoresDecodeFailuresForGpuMessages)
{
    CIflServerService service;
    service.m_inflightHandlers[71U] = {nullptr, 1U};

    runtime::Message* badComplete =
        runtime::newMessage(0U, INFERLOOP::CGpuCompleteMsg::MSG_TYPE);
    ASSERT_NE(badComplete, nullptr);
    service.processMessage(badComplete);
    runtime::deleteMessage(badComplete);

    runtime::Message* badFirstToken =
        runtime::newMessage(0U, INFERLOOP::CGpuFirstTokenMsg::MSG_TYPE);
    ASSERT_NE(badFirstToken, nullptr);
    service.processMessage(badFirstToken);
    runtime::deleteMessage(badFirstToken);

    EXPECT_EQ(service.m_completed, 0U);
    EXPECT_EQ(service.m_inflightHandlers.size(), 1U);
}

TEST(IflServerServiceTest, OnServiceNetworkErrorNullsInflightHandlersAndErasesTrackedHandler)
{
    CIflServerService service;

    auto* handler =
        new runtime::CIflChannelServerServiceHandler<CIflServerService>(
            service,
            RUNTIME_CORE_INVALID_HANDLE,
            11U);
    ASSERT_NE(handler, nullptr);

    service.m_upHandlers.insert(handler);
    service.m_inflightHandlers[91U] = CIflServerService::InflightInfo{handler, 1U};
    service.m_inflightHandlers[92U] = CIflServerService::InflightInfo{nullptr, 2U};
    service.m_inflightHandlers[93U] = CIflServerService::InflightInfo{handler, 3U};

    service.OnServiceNetworkError(handler);

    EXPECT_TRUE(service.m_upHandlers.empty());
    EXPECT_EQ(service.m_inflightHandlers[91U].handler, nullptr);
    EXPECT_EQ(service.m_inflightHandlers[92U].handler, nullptr);
    EXPECT_EQ(service.m_inflightHandlers[93U].handler, nullptr);

    service.OnServiceNetworkError(nullptr);
}

TEST(IflServerServiceTest, OnParseMessageHandlesSuccessUnsupportedTypeAndDecodeFailure)
{
    constexpr std::uint16_t kSchedulerTaskID = 77U;
    MessageSinkTask* sink =
        RegisterMessageSink(INFERLOOP::INFER_SCHEDULER_TYPE, kSchedulerTaskID);
    ASSERT_NE(sink, nullptr);

    CIflServerService service;
    service.setTaskID(kSchedulerTaskID);
    service.m_budgetInitialized = true;

    INFERLOOP::CInferReqMsg req;
    req.m_requestId = 88U;
    req.m_promptTokens = 9U;
    req.m_maxNewTokens = 2U;

    std::vector<char> okFrame = BuildGatewayFrame(req, INFERLOOP::CInferReqMsg::MSG_TYPE);
    const runtime::SMessageParseResult parsed =
        service.OnParseMessage(okFrame.data(), okFrame.size(), nullptr);
    EXPECT_EQ(parsed.m_status, runtime::PARSE_STATUS::kSuccess);
    EXPECT_EQ(MessageSinkTask::receivedCount, 1U);
    EXPECT_TRUE(service.m_inflightHandlers.contains(req.m_requestId));

    std::vector<char> badTypeFrame = BuildGatewayFrame(req, 0xFFFFU);
    runtime::SMessageParseResult badTypeResult =
        service.OnParseMessage(badTypeFrame.data(), badTypeFrame.size(), nullptr);
    EXPECT_EQ(badTypeResult.m_status, runtime::PARSE_STATUS::kFailure);

    std::vector<char> badDecodeFrame =
        BuildGatewayFrame(req, INFERLOOP::CInferReqMsg::MSG_TYPE, 0U);
    runtime::SMessageParseResult badDecodeResult =
        service.OnParseMessage(badDecodeFrame.data(), badDecodeFrame.size(), nullptr);
    EXPECT_EQ(badDecodeResult.m_status, runtime::PARSE_STATUS::kFailure);

    std::vector<char> shortFrame(runtime::GatewayProtServiceMsg::K_MESSAGE_HEAD_SIZE - 1U, '\0');
    runtime::SMessageParseResult shortResult =
        service.OnParseMessage(shortFrame.data(), shortFrame.size(), nullptr);
    EXPECT_EQ(shortResult.m_status, runtime::PARSE_STATUS::kNotEnoughData);

    UnregisterMessageSink(INFERLOOP::INFER_SCHEDULER_TYPE, kSchedulerTaskID, sink);
}
