// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstdint>
#include <list>
#include <unordered_map>
#include <unordered_set>

#include "runtime_core/protocol/channel/channel_async_acceptor.h"
#include "runtime_core/protocol/gateway/gateway_service.h"
#include "runtime_core/timer/task_timer_handler.h"

#include "common/ifl_channel_server_service_handler.h"
#include "common/ifl_inferloop_id_def.h"
#include "common/ifl_inferloop_msg_def.h"

class CIflInferScheduler;

class CIflServerService final : public runtime::GatewayClientServerService
{
    using CServerHandler = runtime::CIflChannelServerServiceHandler<CIflServerService>;
    using CReportTimerHandler = runtime::TaskTimerHandler<CIflServerService>;

public:
    static constexpr std::uint16_t EN_SERVICE_TYPE = INFERLOOP::SERVER_SERVICE_TYPE;

    CIflServerService();

    std::int32_t OnInit() noexcept override;
    std::int32_t OnExit() noexcept override;

    typename runtime::GatewayClientServerService::ChannelHandler* AllocateChannelServiceHandler() noexcept override;
    void getSubMsgTypeList(std::list<std::uint16_t>& msgTypeList) noexcept override;
    void processMessage(runtime::Message* message) noexcept;

    runtime::SMessageParseResult OnParseMessage(char* buffer,
                                                std::size_t bufferLen,
                                                CServerHandler* handler) noexcept;

    void OnChannelAccept(runtime::socket::handle_type handle) noexcept override;
    void OnAccept(runtime::socket::handle_type handle) noexcept;

    std::int32_t OnGatewayMsg(INFERLOOP::CInferReqMsg& req, CServerHandler* handler) noexcept;
    void OnGpuCompleteMsg(INFERLOOP::CGpuCompleteMsg& msg) noexcept;
    void OnGpuFirstTokenMsg(INFERLOOP::CGpuFirstTokenMsg& msg) noexcept;
    void OnServiceNetworkError(CServerHandler* handler);

    void OnTimeout(CReportTimerHandler* timerHandler);

private:
    struct InflightInfo
    {
        CServerHandler* handler{nullptr};
        std::uint64_t admitTsUs{0};
    };

    bool ResolveCudaService() noexcept;
    bool EnsureQueueCapacity() noexcept;
    void SendBootstrapCredit(CServerHandler* handler) noexcept;
    void BroadcastBootstrapCredit() noexcept;
    void SendImmediateFailure(std::uint64_t requestId,
                              std::uint64_t admitTsUs,
                              CServerHandler* handler,
                              std::int32_t statusCode) noexcept;

    runtime::ChannelAsyncAcceptor<CIflServerService> m_acceptor;
    std::unordered_set<CServerHandler*> m_upHandlers;
    CIflInferScheduler* m_pCudaService{nullptr};
    bool m_budgetInitialized{false};

    CReportTimerHandler m_reportTimer;

    std::int32_t m_boundDeviceId{-1};
    std::uint32_t m_maxQueueSlots{0};
    std::uint32_t m_maxTotalTasks{0};
    bool m_queueCapacityResolved{false};

    std::unordered_map<std::uint64_t, InflightInfo> m_inflightHandlers;

    std::uint64_t m_rx{0};
    std::uint64_t m_completed{0};
    std::uint64_t m_dispatches{0};
};
