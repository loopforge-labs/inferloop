// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstring>
#include <new>
#include <sys/socket.h>
#include <vector>

#include <gtest/gtest.h>

#define private public
#include "inferloop/agent/ifl_agent_service.h"
#undef private

#include "runtime_core/message_encoding/decode_context.h"
#include "runtime_core/os/os_time.h"
#include "runtime_core/outbound_message.h"
#include "runtime_core/protocol/gateway/gateway_service_msg.h"
#include "runtime_core/transmit/ip_address.h"

namespace
{
    template <typename TMessage>
    bool ReadGatewayFrame(const int fd, TMessage& decoded, const std::uint16_t expectedMsgType)
    {
        char buffer[512]{};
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

    template <typename TMessage>
    std::vector<char> BuildGatewayFrame(TMessage& messageValue,
                                        const std::uint16_t msgType,
                                        const std::size_t bodyLenOverride = static_cast<std::size_t>(-1))
    {
        runtime::Message* message = runtime::prepareMessage(messageValue);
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

    runtime::CIflChannelClientServiceHandler<CIflAgentService>* CreateDownstreamHandler(
        CIflAgentService& service,
        const runtime::socket::handle_type fd,
        const std::uint32_t handleID)
    {
        runtime::CIflChannelClientServiceHandler<CIflAgentService>* handler = nullptr;
        const runtime::IpAddress remote("127.0.0.1", 9999);
        const runtime::IpAddress local("127.0.0.1", 0);
        handler = new (std::nothrow) runtime::CIflChannelClientServiceHandler<CIflAgentService>(
            service, fd, handleID, remote, local, runtime::PROT_TYPE::kTcp);
        if (handler != nullptr && handler->Init(4096U) != 0)
        {
            handler->setHandle(RUNTIME_CORE_INVALID_HANDLE);
            delete handler;
            handler = nullptr;
        }
        return handler;
    }

} // namespace

TEST(IflAgentServiceTest, CapacityHelpersAndSelectionRespectCreditAndRoundRobinModes)
{
    CIflAgentService service;
    service.m_downstreams.resize(3);

    auto* connected0 =
        reinterpret_cast<runtime::CIflChannelClientServiceHandler<CIflAgentService>*>(0x1);
    auto* connected1 =
        reinterpret_cast<runtime::CIflChannelClientServiceHandler<CIflAgentService>*>(0x2);

    service.m_downstreams[0].handleID = 101U;
    service.m_downstreams[0].handler = connected0;
    service.m_downstreams[0].creditAnnounced = true;
    service.m_downstreams[0].maxQueueSlots = 9U;
    service.m_downstreams[0].queueSlotsRemaining = 7U;
    service.m_downstreams[0].totalTaskCapacity = 10U;
    service.m_downstreams[0].totalTasksInSystem = 8U;
    service.m_downstreams[0].inflightCount = 1U;

    service.m_downstreams[1].handleID = 102U;
    service.m_downstreams[1].handler = connected1;
    service.m_downstreams[1].creditAnnounced = true;
    service.m_downstreams[1].maxQueueSlots = 20U;
    service.m_downstreams[1].queueSlotsRemaining = 16U;
    service.m_downstreams[1].totalTaskCapacity = 20U;
    service.m_downstreams[1].totalTasksInSystem = 4U;
    service.m_downstreams[1].inflightCount = 5U;

    service.m_downstreams[2].handleID = 103U;
    service.m_downstreams[2].handler = connected1;
    service.m_downstreams[2].creditAnnounced = false;

    service.m_downstreamIndexByHandleID[101U] = 0U;
    service.m_downstreamIndexByHandleID[102U] = 1U;
    service.m_downstreamIndexByHandleID[103U] = 2U;

    EXPECT_EQ(service.DownstreamAvailableCapacity(service.m_downstreams[2]), 0U);

    service.m_serverQueueHighWatermark = 6U;
    EXPECT_EQ(service.DownstreamAvailableCapacity(service.m_downstreams[0]), 0U);
    EXPECT_EQ(service.DownstreamAvailableCapacity(service.m_downstreams[1]), 1U);
    EXPECT_TRUE(service.ShouldKeepGateOpen());

    service.m_serverQueueHighWatermark = 0U;
    CIflAgentService::DownstreamState* selected = service.SelectDownstream();
    ASSERT_NE(selected, nullptr);
    EXPECT_EQ(selected->handleID, 102U);
    EXPECT_EQ(service.m_nextDownstreamPick, 2U);

    service.m_disableCredit = true;
    service.m_nextDownstreamPick = 1U;
    selected = service.SelectDownstream();
    ASSERT_NE(selected, nullptr);
    EXPECT_EQ(selected->handleID, 102U);
    EXPECT_EQ(service.m_nextDownstreamPick, 2U);

    service.m_downstreams[0].handler = nullptr;
    service.m_downstreams[1].handler = nullptr;
    service.m_downstreams[2].handler = nullptr;
    EXPECT_FALSE(service.ShouldKeepGateOpen());
    EXPECT_EQ(service.SelectDownstream(), nullptr);
}

TEST(IflAgentServiceTest, ServerCreditUpdateDispatchesQueuedRequestToDownstream)
{
    int downstreamPair[2]{-1, -1};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM, 0, downstreamPair), 0);

    CIflAgentService service;
    auto* downstream = CreateDownstreamHandler(service, downstreamPair[0], 201U);
    ASSERT_NE(downstream, nullptr);

    service.m_downstreams.resize(1);
    service.m_downstreams[0].handleID = 201U;
    service.m_downstreams[0].endpoint = "server-a";
    service.m_downstreams[0].handler = downstream;
    service.m_downstreamIndexByHandleID[201U] = 0U;
    service.m_maxQueueWaitUs = 0U;

    INFERLOOP::CInferReqMsg queuedReq;
    queuedReq.m_requestId = 9001U;
    queuedReq.m_promptTokens = 12U;
    queuedReq.m_maxNewTokens = 4U;
    service.m_waitingRequests.push_back(CIflAgentService::QueuedReq{queuedReq, runtime::MessageAddress(), 0U});

    INFERLOOP::CServerCreditMsg credit{};
    credit.m_maxQueueSlots = 8U;
    credit.m_queueSlotsRemaining = 5U;
    credit.m_totalTaskCapacity = 14U;
    credit.m_totalTasksInSystem = 2U;
    credit.m_lastDecodeStepUs = 321U;
    credit.m_activeCount = 1U;
    credit.m_queuedCount = 1U;

    EXPECT_EQ(service.OnGatewayMsg(credit, downstream), 0);
    EXPECT_TRUE(service.m_downstreams[0].creditAnnounced);
    EXPECT_EQ(service.m_downstreams[0].maxQueueSlots, 8U);
    EXPECT_EQ(service.m_downstreams[0].queueSlotsRemaining, 5U);
    EXPECT_EQ(service.m_downstreams[0].totalTaskCapacity, 14U);
    EXPECT_EQ(service.m_downstreams[0].totalTasksInSystem, 2U);
    EXPECT_EQ(service.m_downstreams[0].lastStepTimeUs, 321U);
    EXPECT_TRUE(service.m_waitingRequests.empty());
    ASSERT_EQ(service.m_reqToHandler.size(), 1U);
    EXPECT_TRUE(service.m_reqToHandler.contains(9001U));
    EXPECT_EQ(service.m_downstreams[0].inflightCount, 1U);


    runtime::socket::CloseSocket(downstreamPair[0], runtime::socket::CloseMode::Immediate);
    runtime::socket::CloseSocket(downstreamPair[1], runtime::socket::CloseMode::Immediate);
    downstream->setHandle(RUNTIME_CORE_INVALID_HANDLE);
    delete downstream;
}

TEST(IflAgentServiceTest, InferResponseCleansRouteUpdatesEwmaAndForwardsUpstream)
{
    int downstreamPair[2]{-1, -1};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM, 0, downstreamPair), 0);

    CIflAgentService service;
    auto* downstream = CreateDownstreamHandler(service, downstreamPair[0], 302U);
    ASSERT_NE(downstream, nullptr);

    service.m_enableAdaptiveAdmission = true;
    service.m_downstreams.resize(1);
    service.m_downstreams[0].handleID = 302U;
    service.m_downstreams[0].endpoint = "server-b";
    service.m_downstreams[0].handler = downstream;
    service.m_downstreams[0].creditAnnounced = true;
    service.m_downstreams[0].inflightCount = 1U;
    service.m_downstreams[0].queueSlotsRemaining = 7U;
    service.m_downstreams[0].totalTaskCapacity = 12U;
    service.m_downstreams[0].totalTasksInSystem = 4U;
    service.m_downstreams[0].activeCount = 2U;
    service.m_downstreams[0].queuedCount = 2U;
    service.m_downstreams[0].ttftEwmaUs = 100U;
    service.m_downstreams[0].itlEwmaUs = 50U;
    service.m_downstreams[0].lastStepTimeUs = 40U;
    service.m_downstreamIndexByHandleID[302U] = 0U;

    service.m_reqToHandler[9100U] = {runtime::MessageAddress(1U, 1U), 302U, 123U, 0U, nullptr};

    INFERLOOP::CInferRspMsg rsp{};
    rsp.m_requestId = 9100U;
    rsp.m_statusCode = INFERLOOP::EN_STATUS_OK;
    rsp.m_admitTsUs = 555U;
    rsp.m_ttftUs = 200U;
    rsp.m_e2eUs = 700U;
    rsp.m_tokenCount = 9U;
    rsp.m_itlUs = 150U;
    rsp.m_lastDecodeStepUs = 100U;
    rsp.m_queueSlotsRemaining = 6U;
    rsp.m_totalTaskCapacity = 13U;
    rsp.m_totalTasksInSystem = 3U;
    rsp.m_activeCount = 1U;
    rsp.m_queuedCount = 1U;

    EXPECT_EQ(service.OnGatewayMsg(rsp, downstream), 0);
    EXPECT_FALSE(service.m_reqToHandler.contains(9100U));
    EXPECT_EQ(service.m_downstreams[0].inflightCount, 0U);
    EXPECT_EQ(service.m_downstreams[0].ttftEwmaUs, 130U);
    EXPECT_EQ(service.m_downstreams[0].itlEwmaUs, 80U);
    EXPECT_EQ(service.m_downstreams[0].lastStepTimeUs, 58U);
    EXPECT_EQ(service.m_downstreams[0].queueSlotsRemaining, 6U);
    EXPECT_EQ(service.m_downstreams[0].totalTaskCapacity, 13U);
    EXPECT_EQ(service.m_downstreams[0].totalTasksInSystem, 3U);
    EXPECT_EQ(service.m_downstreams[0].activeCount, 1U);
    EXPECT_EQ(service.m_downstreams[0].queuedCount, 1U);
    EXPECT_EQ(service.m_tx, 1U);

    runtime::socket::CloseSocket(downstreamPair[0], runtime::socket::CloseMode::Immediate);
    runtime::socket::CloseSocket(downstreamPair[1], runtime::socket::CloseMode::Immediate);
    downstream->setHandle(RUNTIME_CORE_INVALID_HANDLE);
    delete downstream;
}

TEST(IflAgentServiceTest, TokenMessageCancelsTimeoutAndForwardsUpstream)
{

    CIflAgentService service;

    auto* session = new CIflAgentService::CRequestTimeoutSession(service, 9200U);
    ASSERT_NE(session, nullptr);

    CIflAgentService::PendingRequestRoute route{};
    route.replyAddr = runtime::MessageAddress(1U, 1U);
    route.downstreamHandleID = 77U;
    route.dispatchedAtUs = runtime::socket::SteadyClockUs();
    route.firstTokenAtUs = 0U;
    route.timeoutSession = session;
    service.m_reqToHandler[9200U] = route;

    INFERLOOP::CTokenMsg tok{};
    tok.m_requestId = 9200U;
    tok.m_tokenText = "A";
    tok.m_isLast = 0;
    tok.m_ttftUs = 11U;

    EXPECT_EQ(service.OnGatewayMsg(tok, nullptr), 0);
    ASSERT_TRUE(service.m_reqToHandler.contains(9200U));
    EXPECT_GT(service.m_reqToHandler[9200U].firstTokenAtUs, 0U);
    EXPECT_EQ(service.m_reqToHandler[9200U].timeoutSession, nullptr);
    EXPECT_EQ(service.m_tx, 1U);

}

TEST(IflAgentServiceTest, OnGatewayMsgReturnsSendFailWhenNoDownstreamIsConnected)
{

    CIflAgentService service;

    INFERLOOP::CInferReqMsg req{};
    req.m_requestId = 9301U;
    req.m_promptTokens = 8U;
    req.m_maxNewTokens = 3U;

    EXPECT_EQ(service.OnMsg(req, runtime::MessageAddress()), 0);
    EXPECT_EQ(service.m_rx, 1U);
    EXPECT_EQ(service.m_drop, 1U);
    EXPECT_TRUE(service.m_waitingRequests.empty());
    EXPECT_TRUE(service.m_reqToHandler.empty());

}

TEST(IflAgentServiceTest, OnGatewayMsgRejectsExpiredDeadlineWhenCreditIsDisabled)
{
    int downstreamPair[2]{-1, -1};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM, 0, downstreamPair), 0);

    CIflAgentService service;
    auto* downstream = CreateDownstreamHandler(service, downstreamPair[0], 512U);
    ASSERT_NE(downstream, nullptr);

    service.m_disableCredit = true;
    service.m_downstreams.resize(1);
    service.m_downstreams[0].handleID = 512U;
    service.m_downstreams[0].handler = downstream;
    service.m_downstreams[0].endpoint = "server-c";
    service.m_downstreamIndexByHandleID[512U] = 0U;

    INFERLOOP::CInferReqMsg req{};
    req.m_requestId = 9302U;
    req.m_submitTsUs = runtime::socket::SteadyClockUs() - 100'000ULL;
    req.m_deadlineBudgetUs = 60'000ULL;

    EXPECT_EQ(service.OnMsg(req, runtime::MessageAddress()), 0);
    EXPECT_EQ(service.m_drop, 1U);
    EXPECT_EQ(service.m_downstreams[0].inflightCount, 0U);
    EXPECT_FALSE(service.m_reqToHandler.contains(9302U));

    runtime::socket::CloseSocket(downstreamPair[0], runtime::socket::CloseMode::Immediate);
    runtime::socket::CloseSocket(downstreamPair[1], runtime::socket::CloseMode::Immediate);
    downstream->setHandle(RUNTIME_CORE_INVALID_HANDLE);
    delete downstream;
}

TEST(IflAgentServiceTest, OnGatewayMsgRejectsWhenZeroLocalQueueCapacity)
{
    int downstreamPair[2]{-1, -1};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM, 0, downstreamPair), 0);

    CIflAgentService service;
    auto* downstream = CreateDownstreamHandler(service, downstreamPair[0], 522U);
    ASSERT_NE(downstream, nullptr);

    service.m_reqCacheCapacity = 0U;
    service.m_downstreams.resize(1);
    service.m_downstreams[0].handleID = 522U;
    service.m_downstreams[0].handler = downstream;
    service.m_downstreams[0].endpoint = "server-d";
    service.m_downstreamIndexByHandleID[522U] = 0U;

    INFERLOOP::CInferReqMsg req{};
    req.m_requestId = 9303U;

    EXPECT_EQ(service.OnMsg(req, runtime::MessageAddress()), 0);
    EXPECT_EQ(service.m_drop, 1U);
    EXPECT_TRUE(service.m_waitingRequests.empty());
    EXPECT_TRUE(service.m_gateClosed);
    EXPECT_EQ(service.m_creditGateCloseCount, 1U);

    runtime::socket::CloseSocket(downstreamPair[0], runtime::socket::CloseMode::Immediate);
    runtime::socket::CloseSocket(downstreamPair[1], runtime::socket::CloseMode::Immediate);
    downstream->setHandle(RUNTIME_CORE_INVALID_HANDLE);
    delete downstream;
}

TEST(IflAgentServiceTest, OnGatewayMsgRejectsWhenLocalQueueIsAlreadyFull)
{
    int downstreamPair[2]{-1, -1};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM, 0, downstreamPair), 0);

    CIflAgentService service;
    auto* downstream = CreateDownstreamHandler(service, downstreamPair[0], 532U);
    ASSERT_NE(downstream, nullptr);

    service.m_reqCacheCapacity = 1U;
    service.m_downstreams.resize(1);
    service.m_downstreams[0].handleID = 532U;
    service.m_downstreams[0].handler = downstream;
    service.m_downstreams[0].endpoint = "server-e";
    service.m_downstreamIndexByHandleID[532U] = 0U;

    INFERLOOP::CInferReqMsg queued{};
    queued.m_requestId = 100U;
    service.m_waitingRequests.push_back(CIflAgentService::QueuedReq{queued, runtime::MessageAddress(), runtime::socket::SteadyClockUs()});

    INFERLOOP::CInferReqMsg req{};
    req.m_requestId = 9304U;

    EXPECT_EQ(service.OnMsg(req, runtime::MessageAddress()), 0);
    EXPECT_EQ(service.m_drop, 1U);
    ASSERT_EQ(service.m_waitingRequests.size(), 1U);
    EXPECT_EQ(service.m_waitingRequests.front().req.m_requestId, 100U);

    runtime::socket::CloseSocket(downstreamPair[0], runtime::socket::CloseMode::Immediate);
    runtime::socket::CloseSocket(downstreamPair[1], runtime::socket::CloseMode::Immediate);
    downstream->setHandle(RUNTIME_CORE_INVALID_HANDLE);
    delete downstream;
}

TEST(IflAgentServiceTest, ExpireStaleQueuedRequestsReturnsQueueTimeoutAndRetainsFreshEntries)
{

    CIflAgentService service;

    service.m_maxQueueWaitUs = 100U;

    INFERLOOP::CInferReqMsg stale{};
    stale.m_requestId = 9305U;
    INFERLOOP::CInferReqMsg fresh{};
    fresh.m_requestId = 9306U;

    service.m_waitingRequests.push_back(
        {stale, runtime::MessageAddress(), runtime::socket::SteadyClockUs() - 1'000ULL});
    service.m_waitingRequests.push_back(
        {fresh, runtime::MessageAddress(), runtime::socket::SteadyClockUs()});

    service.ExpireStaleQueuedRequests();

    EXPECT_EQ(service.m_drop, 1U);
    ASSERT_EQ(service.m_waitingRequests.size(), 1U);
    EXPECT_EQ(service.m_waitingRequests.front().req.m_requestId, 9306U);

}

TEST(IflAgentServiceTest, PerRequestTimeoutReturnsQueueTimeoutBeforeFirstToken)
{

    CIflAgentService service;

    auto* session = new CIflAgentService::CRequestTimeoutSession(service, 9307U);
    ASSERT_NE(session, nullptr);

    CIflAgentService::PendingRequestRoute route{};
    route.replyAddr = runtime::MessageAddress(1U, 1U);
    route.downstreamHandleID = 88U;
    route.dispatchedAtUs = runtime::socket::SteadyClockUs() - 5'000ULL;
    route.firstTokenAtUs = 0U;
    route.timeoutSession = session;
    service.m_reqToHandler[9307U] = route;

    service.OnTimeout(session);

    ASSERT_TRUE(service.m_reqToHandler.contains(9307U));
    EXPECT_EQ(service.m_reqToHandler[9307U].replyAddr, runtime::MessageAddress());
    EXPECT_EQ(service.m_reqToHandler[9307U].timeoutSession, nullptr);
    EXPECT_EQ(service.m_drop, 1U);

}

TEST(IflAgentServiceTest, DownstreamNetworkErrorFailsInflightRequestsAndResetsSnapshot)
{
    int downstreamPair[2]{-1, -1};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM, 0, downstreamPair), 0);

    CIflAgentService service;
    auto* downstream = CreateDownstreamHandler(service, downstreamPair[0], 562U);
    ASSERT_NE(downstream, nullptr);

    service.m_downstreams.resize(1);
    service.m_downstreams[0].handleID = 562U;
    service.m_downstreams[0].handler = downstream;
    service.m_downstreams[0].endpoint = "server-f";
    service.m_downstreams[0].creditAnnounced = true;
    service.m_downstreams[0].maxQueueSlots = 9U;
    service.m_downstreams[0].queueSlotsRemaining = 4U;
    service.m_downstreams[0].totalTaskCapacity = 10U;
    service.m_downstreams[0].totalTasksInSystem = 6U;
    service.m_downstreams[0].activeCount = 2U;
    service.m_downstreams[0].queuedCount = 3U;
    service.m_downstreams[0].inflightCount = 1U;
    service.m_downstreams[0].lastStepTimeUs = 77U;
    service.m_downstreams[0].ttftEwmaUs = 88U;
    service.m_downstreams[0].itlEwmaUs = 99U;
    service.m_downstreamIndexByHandleID[562U] = 0U;

    auto* session = new CIflAgentService::CRequestTimeoutSession(service, 9308U);
    ASSERT_NE(session, nullptr);
    service.m_reqToHandler[9308U] = {runtime::MessageAddress(), 562U, runtime::socket::SteadyClockUs(), 0U, session};

    service.OnServiceNetworkError(downstream);

    EXPECT_EQ(service.m_drop, 1U);
    EXPECT_TRUE(service.m_reqToHandler.empty());
    EXPECT_EQ(service.m_downstreams[0].handler, nullptr);
    EXPECT_FALSE(service.m_downstreams[0].creditAnnounced);
    EXPECT_EQ(service.m_downstreams[0].maxQueueSlots, 0U);
    EXPECT_EQ(service.m_downstreams[0].queueSlotsRemaining, 0U);
    EXPECT_EQ(service.m_downstreams[0].totalTaskCapacity, 0U);
    EXPECT_EQ(service.m_downstreams[0].totalTasksInSystem, 0U);
    EXPECT_EQ(service.m_downstreams[0].activeCount, 0U);
    EXPECT_EQ(service.m_downstreams[0].queuedCount, 0U);
    EXPECT_EQ(service.m_downstreams[0].inflightCount, 0U);
    EXPECT_EQ(service.m_downstreams[0].lastStepTimeUs, 0U);
    EXPECT_EQ(service.m_downstreams[0].ttftEwmaUs, 0U);
    EXPECT_EQ(service.m_downstreams[0].itlEwmaUs, 0U);

    runtime::socket::CloseSocket(downstreamPair[1], runtime::socket::CloseMode::Immediate);
}

TEST(IflAgentServiceTest, OnParseMessageRejectsUpstreamFramesOnDownstreamParser)
{
    int downstreamPair[2]{-1, -1};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM, 0, downstreamPair), 0);

    CIflAgentService service;
    auto* downstream = CreateDownstreamHandler(service, downstreamPair[0], 571U);
    ASSERT_NE(downstream, nullptr);

    service.m_disableCredit = true;
    service.m_downstreams.resize(1);
    service.m_downstreams[0].handleID = 571U;
    service.m_downstreams[0].handler = downstream;
    service.m_downstreams[0].endpoint = "server-g";
    service.m_downstreamIndexByHandleID[571U] = 0U;

    INFERLOOP::CInferReqMsg req{};
    req.m_requestId = 9309U;
    req.m_promptTokens = 7U;
    req.m_maxNewTokens = 5U;

    std::vector<char> okFrame = BuildGatewayFrame(req, INFERLOOP::CInferReqMsg::MSG_TYPE);
    runtime::SMessageParseResult parsed =
        service.OnParseMessage(okFrame.data(),
                               okFrame.size(),
                               static_cast<runtime::CIflChannelClientServiceHandler<CIflAgentService>*>(nullptr));
    EXPECT_EQ(parsed.m_status, runtime::PARSE_STATUS::kFailure);
    EXPECT_FALSE(service.m_reqToHandler.contains(9309U));


    std::vector<char> badTypeFrame = BuildGatewayFrame(req, 0xFFFEU);
    runtime::SMessageParseResult badType =
        service.OnParseMessage(badTypeFrame.data(),
                               badTypeFrame.size(),
                               static_cast<runtime::CIflChannelClientServiceHandler<CIflAgentService>*>(nullptr));
    EXPECT_EQ(badType.m_status, runtime::PARSE_STATUS::kFailure);

    std::vector<char> badDecodeFrame =
        BuildGatewayFrame(req, INFERLOOP::CInferReqMsg::MSG_TYPE, 0U);
    runtime::SMessageParseResult badDecode =
        service.OnParseMessage(badDecodeFrame.data(),
                               badDecodeFrame.size(),
                               static_cast<runtime::CIflChannelClientServiceHandler<CIflAgentService>*>(nullptr));
    EXPECT_EQ(badDecode.m_status, runtime::PARSE_STATUS::kFailure);

    std::vector<char> shortFrame(runtime::GatewayProtServiceMsg::K_MESSAGE_HEAD_SIZE - 1U, '\0');
    runtime::SMessageParseResult shortResult =
        service.OnParseMessage(shortFrame.data(),
                               shortFrame.size(),
                               static_cast<runtime::CIflChannelClientServiceHandler<CIflAgentService>*>(nullptr));
    EXPECT_EQ(shortResult.m_status, runtime::PARSE_STATUS::kNotEnoughData);

    runtime::socket::CloseSocket(downstreamPair[0], runtime::socket::CloseMode::Immediate);
    runtime::socket::CloseSocket(downstreamPair[1], runtime::socket::CloseMode::Immediate);
    downstream->setHandle(RUNTIME_CORE_INVALID_HANDLE);
    delete downstream;
}

TEST(IflAgentServiceTest, OnParseMessageHandlesDownstreamMessagesAndFailures)
{
    int downstreamPair[2]{-1, -1};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM, 0, downstreamPair), 0);

    CIflAgentService service;
    auto* downstream = CreateDownstreamHandler(service, downstreamPair[0], 582U);
    ASSERT_NE(downstream, nullptr);

    service.m_enableAdaptiveAdmission = true;
    service.m_downstreams.resize(1);
    service.m_downstreams[0].handleID = 582U;
    service.m_downstreams[0].handler = downstream;
    service.m_downstreams[0].endpoint = "server-h";
    service.m_downstreams[0].creditAnnounced = true;
    service.m_downstreams[0].inflightCount = 1U;
    service.m_downstreams[0].ttftEwmaUs = 100U;
    service.m_downstreams[0].itlEwmaUs = 60U;
    service.m_downstreams[0].lastStepTimeUs = 20U;
    service.m_downstreamIndexByHandleID[582U] = 0U;

    CIflAgentService::PendingRequestRoute tokenRoute{};
    tokenRoute.replyAddr = runtime::MessageAddress(1U, 1U);
    tokenRoute.downstreamHandleID = 582U;
    tokenRoute.dispatchedAtUs = runtime::socket::SteadyClockUs() - 3'000ULL;
    service.m_reqToHandler[9310U] = tokenRoute;

    INFERLOOP::CTokenMsg tok{};
    tok.m_requestId = 9310U;
    tok.m_tokenText = "B";
    tok.m_ttftUs = 13U;
    std::vector<char> tokenFrame = BuildGatewayFrame(tok, INFERLOOP::CTokenMsg::MSG_TYPE);
    runtime::SMessageParseResult tokenParsed =
        service.OnParseMessage(tokenFrame.data(), tokenFrame.size(), downstream);
    EXPECT_EQ(tokenParsed.m_status, runtime::PARSE_STATUS::kSuccess);

    EXPECT_EQ(service.m_tx, 1U);

    INFERLOOP::CServerCreditMsg credit{};
    credit.m_maxQueueSlots = 10U;
    credit.m_queueSlotsRemaining = 6U;
    credit.m_totalTaskCapacity = 12U;
    credit.m_totalTasksInSystem = 4U;
    credit.m_lastDecodeStepUs = 77U;
    credit.m_activeCount = 2U;
    credit.m_queuedCount = 1U;
    std::vector<char> creditFrame = BuildGatewayFrame(credit, INFERLOOP::CServerCreditMsg::MSG_TYPE);
    runtime::SMessageParseResult creditParsed =
        service.OnParseMessage(creditFrame.data(), creditFrame.size(), downstream);
    EXPECT_EQ(creditParsed.m_status, runtime::PARSE_STATUS::kSuccess);
    EXPECT_EQ(service.m_downstreams[0].queueSlotsRemaining, 6U);
    EXPECT_EQ(service.m_downstreams[0].totalTaskCapacity, 12U);
    EXPECT_EQ(service.m_downstreams[0].lastStepTimeUs, 77U);

    service.m_reqToHandler[9311U] = {runtime::MessageAddress(1U, 1U), 582U, runtime::socket::SteadyClockUs(), 0U, nullptr};
    INFERLOOP::CInferRspMsg rsp{};
    rsp.m_requestId = 9311U;
    rsp.m_statusCode = INFERLOOP::EN_STATUS_OK;
    rsp.m_ttftUs = 200U;
    rsp.m_itlUs = 100U;
    rsp.m_lastDecodeStepUs = 50U;
    rsp.m_totalTaskCapacity = 14U;
    rsp.m_totalTasksInSystem = 3U;
    rsp.m_queueSlotsRemaining = 5U;
    rsp.m_activeCount = 1U;
    rsp.m_queuedCount = 2U;
    std::vector<char> rspFrame = BuildGatewayFrame(rsp, INFERLOOP::CInferRspMsg::MSG_TYPE);
    runtime::SMessageParseResult rspParsed =
        service.OnParseMessage(rspFrame.data(), rspFrame.size(), downstream);
    EXPECT_EQ(rspParsed.m_status, runtime::PARSE_STATUS::kSuccess);
    EXPECT_FALSE(service.m_reqToHandler.contains(9311U));

    EXPECT_EQ(service.m_tx, 2U);

    std::vector<char> badTypeFrame = BuildGatewayFrame(credit, 0xFFFD);
    runtime::SMessageParseResult badType =
        service.OnParseMessage(badTypeFrame.data(), badTypeFrame.size(), downstream);
    EXPECT_EQ(badType.m_status, runtime::PARSE_STATUS::kFailure);

    std::vector<char> badDecodeFrame =
        BuildGatewayFrame(credit, INFERLOOP::CServerCreditMsg::MSG_TYPE, 0U);
    runtime::SMessageParseResult badDecode =
        service.OnParseMessage(badDecodeFrame.data(), badDecodeFrame.size(), downstream);
    EXPECT_EQ(badDecode.m_status, runtime::PARSE_STATUS::kFailure);

    std::vector<char> shortFrame(runtime::GatewayProtServiceMsg::K_MESSAGE_HEAD_SIZE - 1U, '\0');
    runtime::SMessageParseResult shortResult =
        service.OnParseMessage(shortFrame.data(), shortFrame.size(), downstream);
    EXPECT_EQ(shortResult.m_status, runtime::PARSE_STATUS::kNotEnoughData);
    runtime::socket::CloseSocket(downstreamPair[0], runtime::socket::CloseMode::Immediate);
    runtime::socket::CloseSocket(downstreamPair[1], runtime::socket::CloseMode::Immediate);
    downstream->setHandle(RUNTIME_CORE_INVALID_HANDLE);
    delete downstream;
}
