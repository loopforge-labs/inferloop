// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <list>
#include <string>
#include <unordered_map>
#include <vector>

#include "runtime_core/message_address.h"
#include "runtime_core/protocol/gateway/gateway_service.h"
#include "runtime_core/timer/task_timer_handler.h"

#include "common/ifl_channel_client_service_handler.h"
#include "common/ifl_inferloop_id_def.h"
#include "common/ifl_inferloop_msg_def.h"

/**
 * @class CIflAgentService
 *
 * Pure downstream-client agent: connects to inference servers, routes requests
 * from the OpenAI API gateway (via internal messages) to downstream servers,
 * and forwards responses back via SendMsg.
 *
 * Upstream HTTP connections are now owned by CIflApiGatewayService which
 * sends CInferReqMsg to this service and expects CInferRspMsg / CTokenMsg back.
 */
class CIflAgentService final : public runtime::GatewayClientService
{
    using CClientHandler = runtime::CIflChannelClientServiceHandler<CIflAgentService>;
    using CReportTimerHandler = runtime::TaskTimerHandler<CIflAgentService>;

public:
    static constexpr std::uint16_t EN_SERVICE_TYPE = INFERLOOP::AGENT_SERVICE_TYPE;
    static constexpr std::uint32_t DEFAULT_MAX_QUEUE_WAIT_SEC = 30U;

    CIflAgentService();

    std::int32_t OnInit() noexcept override;
    std::int32_t OnExit() noexcept override;

    // ── Downstream (server) connection callbacks ───────────────────────────
    runtime::SMessageParseResult OnParseMessage(char* buffer,
                                                std::size_t bufferLen,
                                                CClientHandler* handler) noexcept;

    typename runtime::GatewayClientService::ChannelHandler* AllocateChannelServiceHandler() noexcept override;
    void getSubMsgTypeList(std::list<std::uint16_t>& msgTypeList) noexcept override;
    void processMessage(runtime::Message* message) noexcept;

    bool OnChannelConnected(runtime::socket::handle_type handle,
                            std::uint32_t handleID,
                            const runtime::IpAddress& remoteAddr,
                            const runtime::IpAddress& localAddr,
                            runtime::PROT_TYPE protType) noexcept override;

    std::int32_t OnGatewayMsg(INFERLOOP::CTokenMsg& tok, CClientHandler* handler) noexcept;
    std::int32_t OnGatewayMsg(INFERLOOP::CServerCreditMsg& msg, CClientHandler* handler) noexcept;
    std::int32_t OnGatewayMsg(INFERLOOP::CInferRspMsg& rsp, CClientHandler* handler) noexcept;
    void OnServiceNetworkError(CClientHandler* handler);
    void OnSendComplete(CClientHandler* handler);

    // ── Internal messages from CIflApiGatewayService ──────────────────────
    std::int32_t OnMsg(INFERLOOP::CInferReqMsg& req,
                       const runtime::MessageAddress& replyAddr) noexcept;

    void OnTimeout(CReportTimerHandler* timerHandler);

private:
    struct DownstreamState
    {
        std::uint32_t handleID{0};
        std::string endpoint;
        CClientHandler* handler{nullptr};
        std::uint32_t maxQueueSlots{0};
        std::uint32_t queueSlotsRemaining{0};
        std::uint32_t totalTaskCapacity{0};
        std::uint32_t totalTasksInSystem{0};
        std::uint32_t activeCount{0};
        std::uint32_t queuedCount{0};
        bool creditAnnounced{false};
        std::uint64_t lastStepTimeUs{0};
        std::uint32_t inflightCount{0};
        std::uint64_t ttftEwmaUs{0};
        std::uint64_t itlEwmaUs{0};
    };

    class CRequestTimeoutSession final : public runtime::TimerHandler
    {
    public:
        CRequestTimeoutSession(CIflAgentService& service, std::uint64_t requestId) noexcept;
        void OnTimer() noexcept final;
        std::uint64_t m_requestId{0};
    private:
        CIflAgentService& m_service;
    };

    // Associates an in-flight requestId with the reply address (API gateway) and routing info
    struct PendingRequestRoute
    {
        runtime::MessageAddress replyAddr;   // where to send CInferRspMsg / CTokenMsg back
        std::uint32_t downstreamHandleID{0};
        std::uint64_t dispatchedAtUs{0};
        std::uint64_t firstTokenAtUs{0};
        CRequestTimeoutSession* timeoutSession{nullptr};
    };

    struct QueuedReq
    {
        INFERLOOP::CInferReqMsg req;
        runtime::MessageAddress replyAddr;   // where to route the eventual response
        std::uint64_t queuedAtUs{0};
    };

    [[nodiscard]] bool HasConnectedDownstream() const noexcept;
    [[nodiscard]] bool ShouldKeepGateOpen() const noexcept;
    [[nodiscard]] std::uint32_t DownstreamAvailableCapacity(const DownstreamState& ds) const noexcept;
    [[nodiscard]] DownstreamState* SelectDownstream() noexcept;
    [[nodiscard]] DownstreamState* FindDownstreamByHandleID(std::uint32_t handleID) noexcept;
    [[nodiscard]] const DownstreamState* FindDownstreamByHandleID(std::uint32_t handleID) const noexcept;
    bool DispatchToDownstream(const INFERLOOP::CInferReqMsg& req,
                              const runtime::MessageAddress& replyAddr,
                              DownstreamState& downstream) noexcept;
    void DispatchWaitingRequests() noexcept;
    void UpdateBackpressureState() noexcept;
    void ExpireStaleQueuedRequests() noexcept;
    void OnTimeout(CRequestTimeoutSession* session) noexcept;
    void SendFailureToGateway(std::uint64_t requestId,
                              std::int32_t statusCode,
                              const runtime::MessageAddress& replyAddr) noexcept;

    std::vector<DownstreamState> m_downstreams;
    std::unordered_map<std::uint32_t, std::size_t> m_downstreamIndexByHandleID;
    std::size_t m_nextDownstreamPick{0};
    std::deque<QueuedReq> m_waitingRequests;

    std::uint32_t m_serverQueueHighWatermark{0};
    std::uint32_t m_reqCacheCapacity{80};
    std::uint32_t m_reqCacheResumeThreshold{50};
    std::uint64_t m_maxQueueWaitUs{
        static_cast<std::uint64_t>(DEFAULT_MAX_QUEUE_WAIT_SEC) * 1'000'000ULL};
    bool m_disableCredit{false};

    std::uint64_t m_itlMinThresholdUs{0};
    std::uint64_t m_itlMaxThresholdUs{0};
    double m_itlPMax{1.0};
    bool m_enableAdaptiveAdmission{false};

    std::unordered_map<std::uint64_t, PendingRequestRoute> m_reqToHandler;

    CReportTimerHandler m_timer;
    std::uint64_t m_rx{0};
    std::uint64_t m_tx{0};
    std::uint64_t m_drop{0};
    std::uint64_t m_bpSuspend{0};
    std::uint64_t m_bpResume{0};
    std::uint64_t m_creditGateCloseCount{0};
    std::uint64_t m_creditGateOpenCount{0};
    bool m_gateClosed{false};
};
