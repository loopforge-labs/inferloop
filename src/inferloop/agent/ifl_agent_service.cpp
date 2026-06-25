// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"

#include "runtime_core/app_manager.h"
#include "runtime_core/configure/configure.h"
#include "runtime_core/message_encoding/decode_context.h"
#include "runtime_core/os/os_time.h"
#include "runtime_core/protocol/gateway/gateway_service_msg.h"

#include "ifl_agent_service.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <utility>

#include "runtime_core/log.h"

namespace
{
    constexpr std::uint64_t kMaxTimerDelayMs = 1'073'741'823ULL;
    constexpr std::uint64_t kMinUsefulBudgetUs = 50'000ULL;

    struct DownstreamEndpoint
    {
        runtime::RuntimeString ip;
        std::int32_t port{0};
    };

    class CAgentListenCfg
    {
    public:
        CFG_BIND_ATTR(listen_ip, listen_port, type)
        runtime::RuntimeString listen_ip{"0.0.0.0"};
        std::int32_t listen_port{5999};
        runtime::RuntimeString type{"tcp"};
    };

    class CAgentDownCfg
    {
    public:
        CFG_BIND_ATTR(server_ip, server_port, server_list, type)
        runtime::RuntimeString server_ip{"127.0.0.1"};
        std::int32_t server_port{6001};
        runtime::RuntimeString server_list{""};
        runtime::RuntimeString type{"tcp"};
    };

    class CAgentCreditCfg
    {
    public:
        CFG_BIND_ATTR(disable_credit, server_queue_high_watermark,
                      max_queue_wait_sec, req_cache_capacity, req_cache_resume_threshold,
                      itl_min_threshold_us, itl_max_threshold_us, itl_p_max)
        std::int32_t disable_credit{0};
        std::uint32_t server_queue_high_watermark{0};
        std::uint32_t max_queue_wait_sec{CIflAgentService::DEFAULT_MAX_QUEUE_WAIT_SEC};
        std::int32_t req_cache_capacity{80};
        std::int32_t req_cache_resume_threshold{50};
        std::uint64_t itl_min_threshold_us{0};
        std::uint64_t itl_max_threshold_us{0};
        std::int32_t itl_p_max{100};
    };

    std::vector<DownstreamEndpoint> ParseDownstreamEndpoints(const CAgentDownCfg& cfg) noexcept
    {
        std::vector<DownstreamEndpoint> endpoints;
        const std::string raw = cfg.server_list.c_str();
        if (!raw.empty())
        {
            std::size_t start = 0;
            while (start < raw.size())
            {
                const std::size_t end = raw.find_first_of(",;", start);
                const std::string token = raw.substr(start, end - start);
                const std::size_t colon = token.rfind(':');
                if (colon != std::string::npos)
                {
                    DownstreamEndpoint endpoint;
                    endpoint.ip = token.substr(0, colon).c_str();
                    endpoint.port = std::atoi(token.substr(colon + 1).c_str());
                    if (std::strlen(endpoint.ip.c_str()) > 0 && endpoint.port > 0)
                    {
                        endpoints.push_back(endpoint);
                    }
                }
                if (end == std::string::npos)
                {
                    break;
                }
                start = end + 1;
                while (start < raw.size() && (raw[start] == ' ' || raw[start] == '\t'))
                {
                    ++start;
                }
            }
        }

        if (endpoints.empty() && std::strlen(cfg.server_ip.c_str()) > 0 && cfg.server_port > 0)
        {
            endpoints.push_back(DownstreamEndpoint{cfg.server_ip, cfg.server_port});
        }
        return endpoints;
    }

    void DeductDeadlineBudget(INFERLOOP::CInferReqMsg& msg) noexcept
    {
        if (msg.m_deadlineBudgetUs == 0)
        {
            return;
        }
        const auto now = runtime::socket::SteadyClockUs();
        const std::uint64_t elapsedUs =
            (msg.m_submitTsUs > 0 && now > msg.m_submitTsUs) ? (now - msg.m_submitTsUs) : 0ULL;
        if (elapsedUs >= msg.m_deadlineBudgetUs)
        {
            msg.m_deadlineBudgetUs = 1;
            return;
        }
        msg.m_deadlineBudgetUs -= elapsedUs;
    }
} // namespace

CIflAgentService::CRequestTimeoutSession::CRequestTimeoutSession(
    CIflAgentService& service,
    const std::uint64_t requestId) noexcept
    : m_requestId(requestId)
    , m_service(service)
{
}

void CIflAgentService::CRequestTimeoutSession::OnTimer() noexcept
{
    m_service.OnTimeout(this);
}

CIflAgentService::CIflAgentService()
    : m_timer(*this)
{
}

runtime::ServiceReactor::ChannelHandler*
CIflAgentService::AllocateChannelServiceHandler() noexcept
{
    return new (std::nothrow) runtime::ServiceReactor::ChannelServiceHandler<CIflAgentService>(
        this->getChannelHandler(),
        *this,
        *this);
}

void CIflAgentService::getSubMsgTypeList(std::list<std::uint16_t>& msgTypeList) noexcept
{
    msgTypeList.push_back(INFERLOOP::CInferReqMsg::MSG_TYPE);
    runtime::GatewayClientService::getSubMsgTypeList(msgTypeList);
}

void CIflAgentService::processMessage(runtime::Message* message) noexcept
{
    if (message == nullptr)
    {
        return;
    }

    switch (message->getMsgType())
    {
        case INFERLOOP::CInferReqMsg::MSG_TYPE:
        {
            INFERLOOP::CInferReqMsg decodedMsg;
            if (runtime::decodeMessage(decodedMsg, message) == 0)
            {
                const runtime::MessageAddress replyAddr(
                    runtime::AppManager::getNodeType(),
                    runtime::AppManager::getNodeID(),
                    message->getSrcServiceType(),
                    message->getSrcServiceID());
                OnMsg(decodedMsg, replyAddr);
            }
            else
            {
                RUNTIME_CORE_RUN_WARNING_LOG("[inferloop-agent] failed to decode gateway infer request");
            }
            break;
        }
        default:
        {
            runtime::GatewayClientService::processMessage(message);
            break;
        }
    }
}

// OnParseMessage(MessageAddress) removed — upstream now sends pre-decoded CInferReqMsg via SendMsg

runtime::SMessageParseResult CIflAgentService::OnParseMessage(
    char* buffer,
    const std::size_t bufferLen,
    CClientHandler* handler) noexcept
{
    runtime::SMessageParseResult parseResult;
    runtime::GatewayProtServiceMsg header;
    if (!runtime::GatewayParseHeaderAndCheckSize(buffer, bufferLen, header, parseResult))
    {
        return parseResult;
    }

    runtime::DecodeContext context(
        buffer + runtime::GatewayProtServiceMsg::K_MESSAGE_HEAD_SIZE,
        bufferLen - runtime::GatewayProtServiceMsg::K_MESSAGE_HEAD_SIZE);

    switch (header.getMsgType())
    {
        case INFERLOOP::CTokenMsg::MSG_TYPE:
        {
            INFERLOOP::CTokenMsg msg;
            if (msg.decodeValue<runtime::NetItemDecoder>(context) != 0)
            {
                RUNTIME_CORE_RUN_ERROR_LOG("[inferloop-agent] decode error, message type={}",
                                           static_cast<std::uint16_t>(INFERLOOP::CTokenMsg::MSG_TYPE));
                parseResult.m_status = runtime::PARSE_STATUS::kFailure;
                return parseResult;
            }
            if (OnGatewayMsg(msg, handler) != 0)
            {
                parseResult.m_status = runtime::PARSE_STATUS::kFailure;
                return parseResult;
            }
            break;
        }
        case INFERLOOP::CServerCreditMsg::MSG_TYPE:
        {
            INFERLOOP::CServerCreditMsg msg;
            if (msg.decodeValue<runtime::NetItemDecoder>(context) != 0)
            {
                RUNTIME_CORE_RUN_ERROR_LOG("[inferloop-agent] decode error, message type={}",
                                           static_cast<std::uint16_t>(INFERLOOP::CServerCreditMsg::MSG_TYPE));
                parseResult.m_status = runtime::PARSE_STATUS::kFailure;
                return parseResult;
            }
            if (OnGatewayMsg(msg, handler) != 0)
            {
                parseResult.m_status = runtime::PARSE_STATUS::kFailure;
                return parseResult;
            }
            break;
        }
        case INFERLOOP::CInferRspMsg::MSG_TYPE:
        {
            INFERLOOP::CInferRspMsg msg;
            if (msg.decodeValue<runtime::NetItemDecoder>(context) != 0)
            {
                RUNTIME_CORE_RUN_ERROR_LOG("[inferloop-agent] decode error, message type={}",
                                           static_cast<std::uint16_t>(INFERLOOP::CInferRspMsg::MSG_TYPE));
                parseResult.m_status = runtime::PARSE_STATUS::kFailure;
                return parseResult;
            }
            if (OnGatewayMsg(msg, handler) != 0)
            {
                parseResult.m_status = runtime::PARSE_STATUS::kFailure;
                return parseResult;
            }
            break;
        }
        default:
        {
            RUNTIME_CORE_RUN_ERROR_LOG("[inferloop-agent] unsupported downstream gateway message type={}",
                                       header.getMsgType());
            parseResult.m_status = runtime::PARSE_STATUS::kFailure;
            return parseResult;
        }
    }

    parseResult.m_status = runtime::PARSE_STATUS::kSuccess;
    return parseResult;
}

std::int32_t CIflAgentService::OnInit() noexcept
{
    this->setAffinity();
    this->UseMsTimer();
    if (runtime::GatewayClientService::OnInit() != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[inferloop-agent] base init failed");
        return -1;
    }

    CAgentListenCfg listenCfg;
    (void)runtime::Config::getProfileNode("inferloop_agent_server", listenCfg);

    const runtime::PROT_TYPE listenProt =
        runtime::AppManager::Instance()->getProtType(listenCfg.type);
    if (listenProt == runtime::PROT_TYPE::kUnknown)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[inferloop-agent] unknown listen protocol");
        return -1;
    }
    // acceptorStub removed (upstream now uses HTTP gateway)

    CAgentDownCfg downCfg;
    (void)runtime::Config::getProfileNode("inferloop_agent_downstream", downCfg);

    const runtime::PROT_TYPE downProt =
        runtime::AppManager::Instance()->getProtType(downCfg.type);
    if (downProt == runtime::PROT_TYPE::kUnknown)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[inferloop-agent] unknown downstream protocol");
        return -1;
    }

    const auto endpoints = ParseDownstreamEndpoints(downCfg);
    if (endpoints.empty())
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[inferloop-agent] no valid downstream servers configured");
        return -1;
    }

    m_downstreams.clear();
    m_downstreamIndexByHandleID.clear();
    m_downstreams.reserve(endpoints.size());
    for (const auto& endpoint : endpoints)
    {
        DownstreamState state;
        state.handleID = this->AllocHandleID();
        state.endpoint = endpoint.ip.c_str();
        state.endpoint.append(":");
        state.endpoint.append(std::to_string(endpoint.port));
        m_downstreamIndexByHandleID[state.handleID] = m_downstreams.size();
        m_downstreams.push_back(state);

        runtime::IpAddress downAddr(endpoint.ip, static_cast<std::uint16_t>(endpoint.port));
        (void)this->DoConnect(downAddr, state.handleID, downProt);
    }

    CAgentCreditCfg creditCfg;
    (void)runtime::Config::getProfileNode("inferloop_agent_credit", creditCfg);
    m_disableCredit = (creditCfg.disable_credit != 0);
    m_serverQueueHighWatermark = creditCfg.server_queue_high_watermark;
    m_reqCacheCapacity = (creditCfg.req_cache_capacity >= 0)
        ? static_cast<std::uint32_t>(creditCfg.req_cache_capacity)
        : 80U;
    m_reqCacheResumeThreshold = (creditCfg.req_cache_resume_threshold >= 0)
        ? static_cast<std::uint32_t>(creditCfg.req_cache_resume_threshold)
        : 50U;
    if (m_reqCacheCapacity == 0U)
    {
        m_reqCacheResumeThreshold = 0U;
    }
    else if (m_reqCacheResumeThreshold >= m_reqCacheCapacity)
    {
        m_reqCacheResumeThreshold = m_reqCacheCapacity / 2U;
    }

    m_maxQueueWaitUs = static_cast<std::uint64_t>(creditCfg.max_queue_wait_sec) * 1'000'000ULL;
    if (m_maxQueueWaitUs / 1000ULL > kMaxTimerDelayMs)
    {
        RUNTIME_CORE_RUN_WARNING_LOG("[inferloop-agent] max_queue_wait_sec={} exceeds timer-wheel limit ({} ms); disabling agent-side request timeout",
                                     creditCfg.max_queue_wait_sec,
                                     kMaxTimerDelayMs);
        m_maxQueueWaitUs = 0;
    }

    m_itlMinThresholdUs = creditCfg.itl_min_threshold_us;
    m_itlMaxThresholdUs = creditCfg.itl_max_threshold_us;
    m_itlPMax = static_cast<double>(creditCfg.itl_p_max) / 100.0;
    m_enableAdaptiveAdmission =
        (m_itlMinThresholdUs > 0 && m_itlMaxThresholdUs > m_itlMinThresholdUs);

    if (this->setTimer(&m_timer, 1, 1) != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[inferloop-agent] failed to arm report timer");
        return -1;
    }

    RUNTIME_CORE_RUN_INFO_LOG("[inferloop-agent] ready, listen={}:{}, downstream_count={}, credit: disable={}, serverQueueHWM={}, maxQueueWaitUs={}, reqCacheCapacity={}, reqCacheResumeThreshold={}, adaptiveAdmission: enable={}, itlMinUs={}, itlMaxUs={}, pMax={}",
                              listenCfg.listen_ip.c_str(),
                              listenCfg.listen_port,
                              m_downstreams.size(),
                              m_disableCredit ? 1 : 0,
                              m_serverQueueHighWatermark,
                              m_maxQueueWaitUs,
                              m_reqCacheCapacity,
                              m_reqCacheResumeThreshold,
                              m_enableAdaptiveAdmission ? 1 : 0,
                              m_itlMinThresholdUs,
                              m_itlMaxThresholdUs,
                              m_itlPMax);
    return 0;
}

std::int32_t CIflAgentService::OnExit() noexcept
{
    this->CancelTimer(&m_timer);


    for (auto& downstream : m_downstreams)
    {
        if (downstream.handler != nullptr)
        {
            this->OnClientNetworkError(downstream.handler);
            downstream.handler = nullptr;
        }
    }
    m_downstreams.clear();
    m_downstreamIndexByHandleID.clear();

    m_waitingRequests.clear();
    for (auto& [requestId, route] : m_reqToHandler)
    {
        (void)requestId;
        if (route.timeoutSession != nullptr)
        {
            this->CancelTimer(route.timeoutSession);
            delete route.timeoutSession;
            route.timeoutSession = nullptr;
        }
    }
    m_reqToHandler.clear();

    return runtime::GatewayClientService::OnExit();
}

// SuspendUpstreamReadsStub removed

// ResumeUpstreamReadsStub removed

bool CIflAgentService::HasConnectedDownstream() const noexcept
{
    for (const auto& downstream : m_downstreams)
    {
        if (downstream.handler != nullptr)
        {
            return true;
        }
    }
    return false;
}

bool CIflAgentService::ShouldKeepGateOpen() const noexcept
{
    if (!HasConnectedDownstream())
    {
        return false;
    }
    if (m_disableCredit)
    {
        return true;
    }
    for (const auto& downstream : m_downstreams)
    {
        if (DownstreamAvailableCapacity(downstream) > 0)
        {
            return true;
        }
    }
    return false;
}

std::uint32_t CIflAgentService::DownstreamAvailableCapacity(
    const DownstreamState& downstream) const noexcept
{
    if (!downstream.creditAnnounced)
    {
        return 0U;
    }

    if (downstream.totalTaskCapacity > 0)
    {
        const std::uint32_t cap = (m_serverQueueHighWatermark > 0)
            ? std::min(m_serverQueueHighWatermark, downstream.totalTaskCapacity)
            : downstream.totalTaskCapacity;
        const std::uint32_t visibleLoad =
            std::max(downstream.totalTasksInSystem, downstream.inflightCount);
        return (cap > visibleLoad) ? (cap - visibleLoad) : 0U;
    }

    const std::uint32_t cap = (m_serverQueueHighWatermark > 0)
        ? std::min(m_serverQueueHighWatermark, downstream.queueSlotsRemaining)
        : downstream.queueSlotsRemaining;
    return (cap > downstream.inflightCount) ? (cap - downstream.inflightCount) : 0U;
}

CIflAgentService::DownstreamState*
CIflAgentService::FindDownstreamByHandleID(const std::uint32_t handleID) noexcept
{
    const auto it = m_downstreamIndexByHandleID.find(handleID);
    if (it == m_downstreamIndexByHandleID.end() || it->second >= m_downstreams.size())
    {
        return nullptr;
    }
    return &m_downstreams[it->second];
}

const CIflAgentService::DownstreamState*
CIflAgentService::FindDownstreamByHandleID(const std::uint32_t handleID) const noexcept
{
    const auto it = m_downstreamIndexByHandleID.find(handleID);
    if (it == m_downstreamIndexByHandleID.end() || it->second >= m_downstreams.size())
    {
        return nullptr;
    }
    return &m_downstreams[it->second];
}

CIflAgentService::DownstreamState*
CIflAgentService::SelectDownstream() noexcept
{
    DownstreamState* best = nullptr;
    double bestProportion = -1.0;
    DownstreamState* rrConnected = nullptr;

    for (std::size_t offset = 0; offset < m_downstreams.size(); ++offset)
    {
        DownstreamState& downstream =
            m_downstreams[(m_nextDownstreamPick + offset) % m_downstreams.size()];
        if (downstream.handler == nullptr)
        {
            continue;
        }
        if (rrConnected == nullptr)
        {
            rrConnected = &downstream;
        }
        if (!downstream.creditAnnounced)
        {
            continue;
        }

        const std::uint32_t avail = DownstreamAvailableCapacity(downstream);
        if (avail == 0)
        {
            continue;
        }

        if (m_enableAdaptiveAdmission && downstream.itlEwmaUs > 0)
        {
            if (downstream.itlEwmaUs > m_itlMaxThresholdUs)
            {
                continue;
            }
            if (downstream.itlEwmaUs > m_itlMinThresholdUs)
            {
                const double ratio =
                    static_cast<double>(downstream.itlEwmaUs - m_itlMinThresholdUs) /
                    static_cast<double>(m_itlMaxThresholdUs - m_itlMinThresholdUs);
                const double throttleProb = m_itlPMax * ratio;
                if (static_cast<double>(m_rx % 100U) / 100.0 < throttleProb)
                {
                    continue;
                }
            }
        }

        const std::uint32_t totalCap =
            (downstream.totalTaskCapacity > 0) ? downstream.totalTaskCapacity
                                               : downstream.maxQueueSlots;
        const double proportion = (totalCap > 0)
            ? static_cast<double>(avail) / static_cast<double>(totalCap)
            : 0.0;

        if (best == nullptr || proportion > bestProportion)
        {
            best = &downstream;
            bestProportion = proportion;
        }
    }

    if (m_disableCredit)
    {
        if (rrConnected != nullptr && !m_downstreams.empty())
        {
            m_nextDownstreamPick =
                (m_downstreamIndexByHandleID[rrConnected->handleID] + 1) % m_downstreams.size();
        }
        return rrConnected;
    }

    if (best != nullptr && !m_downstreams.empty())
    {
        m_nextDownstreamPick =
            (m_downstreamIndexByHandleID[best->handleID] + 1) % m_downstreams.size();
    }
    return best;
}

bool CIflAgentService::DispatchToDownstream(
    const INFERLOOP::CInferReqMsg& req,
    const runtime::MessageAddress& handler,
    DownstreamState& downstream) noexcept
{
    if (!m_disableCredit && !downstream.creditAnnounced)
    {
        return false;
    }

    const std::uint64_t dispatchUs = runtime::socket::SteadyClockUs();
    CRequestTimeoutSession* timeoutSession = nullptr;
    if (m_maxQueueWaitUs > 0)
    {
        timeoutSession = new (std::nothrow) CRequestTimeoutSession(*this, req.m_requestId);
        if (timeoutSession == nullptr)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("[inferloop-agent] failed to allocate request timeout session, requestId={}",
                                       req.m_requestId);
            return false;
        }
    }

    auto [it, inserted] = m_reqToHandler.emplace(
        req.m_requestId,
        PendingRequestRoute{handler, downstream.handleID, dispatchUs, 0, timeoutSession});
    if (!inserted)
    {
        delete timeoutSession;
        RUNTIME_CORE_RUN_WARNING_LOG("[inferloop-agent] duplicate request route, requestId={}",
                                     req.m_requestId);
        return false;
    }

    if (timeoutSession != nullptr)
    {
        const std::uint64_t timeoutMs64 = std::max<std::uint64_t>(
            1ULL,
            (m_maxQueueWaitUs + 999ULL) / 1000ULL);
        const std::uint32_t timeoutMs = static_cast<std::uint32_t>(
            std::min<std::uint64_t>(timeoutMs64, std::numeric_limits<std::uint32_t>::max()));
        if (this->setMsTimer(timeoutSession, timeoutMs) != 0)
        {
            delete timeoutSession;
            m_reqToHandler.erase(it);
            RUNTIME_CORE_RUN_ERROR_LOG("[inferloop-agent] failed to arm request timeout timer, requestId={}, timeoutMs={}",
                                       req.m_requestId,
                                       timeoutMs);
            return false;
        }
    }

    ++downstream.inflightCount;
    INFERLOOP::CInferReqMsg forwardReq = req;
    const runtime::SEND_STATUS sendStatus = this->SendGatewayMsg(forwardReq, downstream.handler);
    if (sendStatus == runtime::SEND_STATUS::kWaiting ||
        sendStatus == runtime::SEND_STATUS::kPushed)
    {
        RUNTIME_CORE_RUN_WARNING_LOG("[inferloop-agent] downstream send queued, requestId={}, downstream={}, sendStatus={}, inflight={}, queued={}",
                                     req.m_requestId,
                                     downstream.endpoint.c_str(),
                                     static_cast<std::int32_t>(sendStatus),
                                     downstream.inflightCount,
                                     m_waitingRequests.size());
        return true;
    }
    if (sendStatus == runtime::SEND_STATUS::kSucceed)
    {
        return true;
    }

    if (it->second.timeoutSession != nullptr)
    {
        this->CancelTimer(it->second.timeoutSession);
        delete it->second.timeoutSession;
        it->second.timeoutSession = nullptr;
    }
    m_reqToHandler.erase(it);
    if (downstream.inflightCount > 0)
    {
        --downstream.inflightCount;
    }
    return false;
}

void CIflAgentService::DispatchWaitingRequests() noexcept
{
    ExpireStaleQueuedRequests();

    if (m_waitingRequests.empty())
    {
        UpdateBackpressureState();
        return;
    }

    while (!m_waitingRequests.empty())
    {
        DownstreamState* downstream = SelectDownstream();
        if (downstream == nullptr)
        {
            break;
        }

        QueuedReq queued = std::move(m_waitingRequests.front());
        m_waitingRequests.pop_front();
        const std::uint64_t waitedUs =
            (queued.queuedAtUs > 0)
                ? (runtime::socket::SteadyClockUs() - queued.queuedAtUs)
                : 0ULL;

        DeductDeadlineBudget(queued.req);
        if (queued.req.m_deadlineBudgetUs > 0 &&
            queued.req.m_deadlineBudgetUs < kMinUsefulBudgetUs)
        {
            ++m_drop;
            SendFailureToGateway(queued.req.m_requestId,
                                  INFERLOOP::EN_STATUS_DEADLINE_EXCEEDED,
                                  queued.replyAddr);
            continue;
        }

        if (!DispatchToDownstream(queued.req, queued.replyAddr, *downstream))
        {
            ++m_drop;
            SendFailureToGateway(queued.req.m_requestId,
                                  INFERLOOP::EN_STATUS_SEND_FAIL,
                                  queued.replyAddr);
        }
        else
        {
            RUNTIME_CORE_RUN_INFO_LOG("[inferloop-agent] dispatch queued requestId={}, downstream={}, waitedUs={}, queuedRemaining={}, inflightOnDownstream={}",
                                      queued.req.m_requestId,
                                      downstream->endpoint.c_str(),
                                      waitedUs,
                                      m_waitingRequests.size(),
                                      downstream->inflightCount);
        }
    }

    UpdateBackpressureState();
}

void CIflAgentService::UpdateBackpressureState() noexcept
{
    const std::uint32_t queued = static_cast<std::uint32_t>(m_waitingRequests.size());
    const bool gateOpen = ShouldKeepGateOpen();
    if (m_disableCredit)
    {
        if (m_gateClosed)
        {
            ++m_creditGateOpenCount;
            m_gateClosed = false;
            RUNTIME_CORE_RUN_INFO_LOG("[inferloop-agent] gate reopened (credit disabled), queued={}",
                                      queued);
        }
        return;
    }

    if (m_reqCacheCapacity == 0U)
    {
        const bool shouldCloseGate = !gateOpen;
        const bool shouldReopenGate = gateOpen;
        if (shouldCloseGate && !m_gateClosed)
        {
            ++m_creditGateCloseCount;
            m_gateClosed = true;
            RUNTIME_CORE_RUN_WARNING_LOG("[inferloop-agent] zero-queue gate closed, queued={}, gateOpenByCredit={}",
                                         queued,
                                         gateOpen ? 1 : 0);
        }
        else if (shouldReopenGate && m_gateClosed)
        {
            ++m_creditGateOpenCount;
            m_gateClosed = false;
            RUNTIME_CORE_RUN_INFO_LOG("[inferloop-agent] zero-queue gate reopened, queued={}",
                                      queued);
        }
        return;
    }

    const bool shouldCloseGate = (queued >= m_reqCacheCapacity) || !gateOpen;
    const bool shouldReopenGate = (queued < m_reqCacheResumeThreshold) && gateOpen;
    if (shouldCloseGate && !m_gateClosed)
    {
        ++m_creditGateCloseCount;
        m_gateClosed = true;
        RUNTIME_CORE_RUN_WARNING_LOG("[inferloop-agent] gate closed, queued={}, capacity={}, resumeThreshold={}, gateOpenByCredit={}",
                                     queued,
                                     m_reqCacheCapacity,
                                     m_reqCacheResumeThreshold,
                                     gateOpen ? 1 : 0);
    }
    else if (shouldReopenGate && m_gateClosed)
    {
        ++m_creditGateOpenCount;
        m_gateClosed = false;
        RUNTIME_CORE_RUN_INFO_LOG("[inferloop-agent] gate reopened, queued={}, capacity={}, resumeThreshold={}",
                                  queued,
                                  m_reqCacheCapacity,
                                  m_reqCacheResumeThreshold);
    }

    if (m_gateClosed)
    {
    }
    else
    {
    }
}

void CIflAgentService::ExpireStaleQueuedRequests() noexcept
{
    if (m_waitingRequests.empty() || m_maxQueueWaitUs == 0)
    {
        return;
    }

    const auto now = runtime::socket::SteadyClockUs();
    for (auto it = m_waitingRequests.begin(); it != m_waitingRequests.end();)
    {
        const std::uint64_t waitedUs =
            (it->queuedAtUs > 0) ? (now - it->queuedAtUs) : 0ULL;
        if (it->queuedAtUs > 0 && waitedUs > m_maxQueueWaitUs)
        {
            ++m_drop;
            SendFailureToGateway(it->req.m_requestId,
                                  INFERLOOP::EN_STATUS_QUEUE_TIMEOUT,
                                  it->replyAddr);
            RUNTIME_CORE_RUN_WARNING_LOG("[inferloop-agent] queued request timed out, requestId={}, waitedUs={}, queuedRemaining={}",
                                         it->req.m_requestId,
                                         waitedUs,
                                         m_waitingRequests.size());
            it = m_waitingRequests.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

void CIflAgentService::OnTimeout(CRequestTimeoutSession* session) noexcept
{
    if (session == nullptr)
    {
        return;
    }

    auto it = m_reqToHandler.find(session->m_requestId);
    if (it == m_reqToHandler.end())
    {
        delete session;
        return;
    }

    PendingRequestRoute& route = it->second;
    if (route.timeoutSession != session)
    {
        delete session;
        return;
    }

    route.timeoutSession = nullptr;
    if (route.replyAddr != runtime::MessageAddress() && route.firstTokenAtUs == 0 && route.dispatchedAtUs > 0)
    {
        const std::uint64_t now = runtime::socket::SteadyClockUs();
        const std::uint64_t waitedUs = now - route.dispatchedAtUs;
        ++m_drop;
        SendFailureToGateway(session->m_requestId,
                              INFERLOOP::EN_STATUS_QUEUE_TIMEOUT,
                              route.replyAddr);
        route.replyAddr = runtime::MessageAddress();
        RUNTIME_CORE_RUN_WARNING_LOG("[inferloop-agent] per-request timeout before first token, requestId={}, downstreamHandleID={}, waitedUs={}, inflight={}, queued={}",
                                     session->m_requestId,
                                     route.downstreamHandleID,
                                     waitedUs,
                                     m_reqToHandler.size(),
                                     m_waitingRequests.size());
    }
    delete session;
}

// SuspendAcceptorStub removed

// ResumeAcceptorStub removed

void CIflAgentService::SendFailureToGateway(
    const std::uint64_t requestId,
    const std::int32_t statusCode,
    const runtime::MessageAddress& handler) noexcept
{
    if (handler.getServiceType() == 0)
    {
        return;
    }

    INFERLOOP::CInferRspMsg rsp;
    rsp.m_requestId = requestId;
    rsp.m_statusCode = statusCode;
    rsp.m_admitTsUs = 0;
    rsp.m_ttftUs = 0;
    rsp.m_e2eUs = 0;
    (void)this->SendMsg(rsp, handler);
}

// OnChannelAcceptStub removed

// OnAcceptStub removed

std::int32_t CIflAgentService::OnMsg(
    INFERLOOP::CInferReqMsg& req,
    const runtime::MessageAddress& handler) noexcept
{
    ++m_rx;
    DownstreamState* downstream = SelectDownstream();

    if (!HasConnectedDownstream())
    {
        ++m_drop;
        RUNTIME_CORE_RUN_WARNING_LOG("[inferloop-agent] reject requestId={}, reason=no_downstream",
                                     req.m_requestId);
        SendFailureToGateway(req.m_requestId, INFERLOOP::EN_STATUS_SEND_FAIL, handler);
        return 0;
    }

    if (m_disableCredit)
    {
        INFERLOOP::CInferReqMsg forwardReq = req;
        DeductDeadlineBudget(forwardReq);
        if (forwardReq.m_deadlineBudgetUs > 0 &&
            forwardReq.m_deadlineBudgetUs < kMinUsefulBudgetUs)
        {
            ++m_drop;
            SendFailureToGateway(req.m_requestId,
                                  INFERLOOP::EN_STATUS_DEADLINE_EXCEEDED,
                                  handler);
            UpdateBackpressureState();
            return 0;
        }
        if (downstream != nullptr && DispatchToDownstream(forwardReq, handler, *downstream))
        {
            UpdateBackpressureState();
            return 0;
        }
        ++m_drop;
        SendFailureToGateway(req.m_requestId, INFERLOOP::EN_STATUS_SEND_FAIL, handler);
        UpdateBackpressureState();
        return 0;
    }

    const bool gateOpenNow = ShouldKeepGateOpen();
    const bool allowImmediateDispatch =
        (downstream != nullptr) &&
        m_waitingRequests.empty() &&
        gateOpenNow &&
        (!m_gateClosed || m_reqCacheCapacity == 0U);
    if (allowImmediateDispatch)
    {
        INFERLOOP::CInferReqMsg forwardReq = req;
        DeductDeadlineBudget(forwardReq);
        if (forwardReq.m_deadlineBudgetUs > 0 &&
            forwardReq.m_deadlineBudgetUs < kMinUsefulBudgetUs)
        {
            ++m_drop;
            SendFailureToGateway(req.m_requestId,
                                  INFERLOOP::EN_STATUS_DEADLINE_EXCEEDED,
                                  handler);
            UpdateBackpressureState();
            return 0;
        }
        if (DispatchToDownstream(forwardReq, handler, *downstream))
        {
            UpdateBackpressureState();
            return 0;
        }
        ++m_drop;
        SendFailureToGateway(req.m_requestId, INFERLOOP::EN_STATUS_SEND_FAIL, handler);
        UpdateBackpressureState();
        return 0;
    }

    if (m_reqCacheCapacity == 0U)
    {
        ++m_drop;
        RUNTIME_CORE_RUN_WARNING_LOG("[inferloop-agent] fast-reject requestId={}, reason=zero_capacity, gateClosed={}",
                                     req.m_requestId,
                                     m_gateClosed ? 1 : 0);
        SendFailureToGateway(req.m_requestId, INFERLOOP::EN_STATUS_QUEUE_FULL, handler);
        UpdateBackpressureState();
        return 0;
    }

    const std::uint32_t queued = static_cast<std::uint32_t>(m_waitingRequests.size());
    if (queued >= m_reqCacheCapacity)
    {
        ++m_drop;
        RUNTIME_CORE_RUN_WARNING_LOG("[inferloop-agent] reject requestId={}, reason=queue_full, queued={}, capacity={}, gateClosed={}",
                                     req.m_requestId,
                                     queued,
                                     m_reqCacheCapacity,
                                     m_gateClosed ? 1 : 0);
        SendFailureToGateway(req.m_requestId, INFERLOOP::EN_STATUS_QUEUE_FULL, handler);
        UpdateBackpressureState();
        return 0;
    }

    m_waitingRequests.push_back(QueuedReq{req, handler, runtime::socket::SteadyClockUs()});
    RUNTIME_CORE_RUN_INFO_LOG("[inferloop-agent] enqueue requestId={}, queued={}, gateClosed={}, promptTokens={}, maxNewTokens={}",
                              req.m_requestId,
                              m_waitingRequests.size(),
                              m_gateClosed ? 1 : 0,
                              req.m_promptTokens,
                              req.m_maxNewTokens);
    UpdateBackpressureState();
    DispatchWaitingRequests();
    return 0;
}

// OnServiceNetworkError(CServerHandlerStub*) removed

bool CIflAgentService::OnChannelConnected(
    runtime::socket::handle_type handle,
    const std::uint32_t handleID,
    const runtime::IpAddress& remoteAddr,
    const runtime::IpAddress& localAddr,
    const runtime::PROT_TYPE protType) noexcept
{
    constexpr std::size_t kMsgBufSize = 1024U;
    constexpr std::size_t kSendQueueHighWaterMarkBytes = 1024U;
    const int sockBufSize = static_cast<int>(kMsgBufSize);

    CClientHandler* clientHandler = nullptr;
    const std::int32_t ret = runtime::CreateIflClientServiceHandler(
        clientHandler,
        *this,
        handle,
        handleID,
        remoteAddr,
        localAddr,
        protType,
        kMsgBufSize,
        kSendQueueHighWaterMarkBytes);
    if (ret != 0)
    {
        return false;
    }

    (void)runtime::socket::setSockOpt(handle, SOL_SOCKET, SO_SNDBUF, &sockBufSize, sizeof(sockBufSize));
    (void)runtime::socket::setSockOpt(handle, SOL_SOCKET, SO_RCVBUF, &sockBufSize, sizeof(sockBufSize));

    DownstreamState* downstream = FindDownstreamByHandleID(handleID);
    if (downstream == nullptr)
    {
        this->ReleaseHandler(clientHandler);
        RUNTIME_CORE_RUN_WARNING_LOG("[inferloop-agent] connected downstream handle not found, handleID={}",
                                     handleID);
        return false;
    }

    downstream->handler = clientHandler;
    RUNTIME_CORE_RUN_INFO_LOG("[inferloop-agent] connected to server {}", downstream->endpoint.c_str());
    UpdateBackpressureState();
    return true;
}

std::int32_t CIflAgentService::OnGatewayMsg(
    INFERLOOP::CTokenMsg& tok,
    [[maybe_unused]] CClientHandler* handler) noexcept
{
    auto it = m_reqToHandler.find(tok.m_requestId);
    if (it != m_reqToHandler.end())
    {
        if (it->second.firstTokenAtUs == 0 && it->second.dispatchedAtUs > 0)
        {
            it->second.firstTokenAtUs = runtime::socket::SteadyClockUs();
            if (it->second.timeoutSession != nullptr)
            {
                this->CancelTimer(it->second.timeoutSession);
                delete it->second.timeoutSession;
                it->second.timeoutSession = nullptr;
            }
            RUNTIME_CORE_RUN_INFO_LOG("[inferloop-agent] first token observed, requestId={}, downstreamHandleID={}, waitUs={}",
                                      tok.m_requestId,
                                      it->second.downstreamHandleID,
                                      it->second.firstTokenAtUs - it->second.dispatchedAtUs);
        }
        if (it->second.replyAddr != runtime::MessageAddress())
        {
            const runtime::MessageAddress gatewayAddr(INFERLOOP::OPENAI_GATEWAY_SERVICE_TYPE, 1U);
            const std::int32_t sendRc = this->SendMsg(tok, gatewayAddr);
            if (sendRc == 0)
            {
                ++m_tx;
            }
            else
            {
                RUNTIME_CORE_RUN_WARNING_LOG("[inferloop-agent] failed to forward token requestId={}, dest={}",
                                             tok.m_requestId,
                                             gatewayAddr.ToString());
            }
        }
    }
    return 0;
}

std::int32_t CIflAgentService::OnGatewayMsg(
    INFERLOOP::CServerCreditMsg& msg,
    CClientHandler* handler) noexcept
{
    DownstreamState* downstream =
        (handler != nullptr) ? FindDownstreamByHandleID(handler->getHandleID()) : nullptr;
    if (downstream == nullptr)
    {
        return 0;
    }

    downstream->maxQueueSlots = msg.m_maxQueueSlots;
    downstream->queueSlotsRemaining = msg.m_queueSlotsRemaining;
    downstream->totalTaskCapacity = msg.m_totalTaskCapacity;
    downstream->totalTasksInSystem = msg.m_totalTasksInSystem;
    downstream->activeCount = msg.m_activeCount;
    downstream->queuedCount = msg.m_queuedCount;
    if (msg.m_lastDecodeStepUs > 0)
    {
        downstream->lastStepTimeUs = msg.m_lastDecodeStepUs;
    }
    downstream->creditAnnounced = true;
    RUNTIME_CORE_RUN_INFO_LOG("[inferloop-agent] credit update, downstream={}, active={}, queued={}, totalTasks={}/{}, inflight={}",
                              downstream->endpoint.c_str(),
                              downstream->activeCount,
                              downstream->queuedCount,
                              downstream->totalTasksInSystem,
                              downstream->totalTaskCapacity,
                              downstream->inflightCount);

    DispatchWaitingRequests();
    return 0;
}

std::int32_t CIflAgentService::OnGatewayMsg(
    INFERLOOP::CInferRspMsg& rsp,
    CClientHandler* handler) noexcept
{
    DownstreamState* downstream =
        (handler != nullptr) ? FindDownstreamByHandleID(handler->getHandleID()) : nullptr;
    auto it = m_reqToHandler.find(rsp.m_requestId);
    if (it != m_reqToHandler.end())
    {
        runtime::MessageAddress upstream = it->second.replyAddr;
        if (it->second.timeoutSession != nullptr)
        {
            this->CancelTimer(it->second.timeoutSession);
            delete it->second.timeoutSession;
            it->second.timeoutSession = nullptr;
        }
        m_reqToHandler.erase(it);

        if (downstream != nullptr)
        {
            if (downstream->inflightCount > 0)
            {
                --downstream->inflightCount;
            }

            if (m_enableAdaptiveAdmission)
            {
                constexpr double kAlpha = 0.3;
                if (rsp.m_ttftUs > 0)
                {
                    downstream->ttftEwmaUs = (downstream->ttftEwmaUs == 0)
                        ? rsp.m_ttftUs
                        : static_cast<std::uint64_t>(
                              kAlpha * static_cast<double>(rsp.m_ttftUs) +
                              (1.0 - kAlpha) * static_cast<double>(downstream->ttftEwmaUs));
                }
                if (rsp.m_itlUs > 0)
                {
                    downstream->itlEwmaUs = (downstream->itlEwmaUs == 0)
                        ? rsp.m_itlUs
                        : static_cast<std::uint64_t>(
                              kAlpha * static_cast<double>(rsp.m_itlUs) +
                              (1.0 - kAlpha) * static_cast<double>(downstream->itlEwmaUs));
                }
            }

            if (rsp.m_lastDecodeStepUs > 0)
            {
                constexpr double kEwmaAlpha = 0.3;
                if (downstream->lastStepTimeUs == 0)
                {
                    downstream->lastStepTimeUs = rsp.m_lastDecodeStepUs;
                }
                else
                {
                    downstream->lastStepTimeUs = static_cast<std::uint64_t>(
                        kEwmaAlpha * static_cast<double>(rsp.m_lastDecodeStepUs) +
                        (1.0 - kEwmaAlpha) * static_cast<double>(downstream->lastStepTimeUs));
                }
            }
            if (!m_disableCredit)
            {
                downstream->queueSlotsRemaining = rsp.m_queueSlotsRemaining;
            }
            if (rsp.m_totalTaskCapacity > 0)
            {
                downstream->totalTaskCapacity = rsp.m_totalTaskCapacity;
            }
            downstream->totalTasksInSystem = rsp.m_totalTasksInSystem;
            downstream->activeCount = rsp.m_activeCount;
            downstream->queuedCount = rsp.m_queuedCount;
        }

        DispatchWaitingRequests();
        if (upstream != runtime::MessageAddress())
        {
            const runtime::MessageAddress gatewayAddr(INFERLOOP::OPENAI_GATEWAY_SERVICE_TYPE, 1U);
            const std::int32_t sendRc = this->SendMsg(rsp, gatewayAddr);
            if (sendRc == 0)
            {
                ++m_tx;
            }
            else
            {
                RUNTIME_CORE_RUN_WARNING_LOG("[inferloop-agent] failed to forward response requestId={}, dest={}",
                                             rsp.m_requestId,
                                             gatewayAddr.ToString());
            }
        }
        else
        {
            RUNTIME_CORE_RUN_WARNING_LOG("[inferloop-agent] dropping late response, requestId={}, status={}, downstreamHandleID={}",
                                         rsp.m_requestId,
                                         rsp.m_statusCode,
                                         (downstream != nullptr) ? downstream->handleID : 0U);
        }
    }
    else
    {
        UpdateBackpressureState();
    }
    return 0;
}

void CIflAgentService::OnServiceNetworkError(CClientHandler* handler)
{
    if (handler == nullptr)
    {
        return;
    }

    const std::uint32_t handleID = handler->getHandleID();
    this->OnClientNetworkError(handler);

    DownstreamState* downstream = FindDownstreamByHandleID(handleID);
    if (downstream == nullptr)
    {
        return;
    }

    downstream->handler = nullptr;
    downstream->maxQueueSlots = 0;
    downstream->queueSlotsRemaining = 0;
    downstream->totalTaskCapacity = 0;
    downstream->totalTasksInSystem = 0;
    downstream->activeCount = 0;
    downstream->queuedCount = 0;
    downstream->creditAnnounced = false;
    downstream->inflightCount = 0;
    downstream->lastStepTimeUs = 0;
    downstream->ttftEwmaUs = 0;
    downstream->itlEwmaUs = 0;

    for (auto it = m_reqToHandler.begin(); it != m_reqToHandler.end();)
    {
        if (it->second.downstreamHandleID == downstream->handleID)
        {
            if (it->second.timeoutSession != nullptr)
            {
                this->CancelTimer(it->second.timeoutSession);
                delete it->second.timeoutSession;
                it->second.timeoutSession = nullptr;
            }
            if (it->second.replyAddr != runtime::MessageAddress())
            {
                SendFailureToGateway(it->first,
                                      INFERLOOP::EN_STATUS_SEND_FAIL,
                                      it->second.replyAddr);
            }
            ++m_drop;
            it = m_reqToHandler.erase(it);
        }
        else
        {
            ++it;
        }
    }

    DispatchWaitingRequests();
    UpdateBackpressureState();
    RUNTIME_CORE_RUN_WARNING_LOG("[inferloop-agent] server disconnected: {}",
                                 downstream->endpoint.c_str());
}

void CIflAgentService::OnSendComplete([[maybe_unused]] CClientHandler* handler)
{
    {
        UpdateBackpressureState();
    }
}

void CIflAgentService::OnTimeout([[maybe_unused]] CReportTimerHandler* timerHandler)
{
    ExpireStaleQueuedRequests();

    std::uint32_t connectedDownstreams = 0;
    std::uint32_t totalQueueSlotsRemaining = 0;
    std::uint32_t totalTaskCapacity = 0;
    std::uint32_t totalTasksInSystem = 0;
    std::uint32_t totalAvailableCapacity = 0;
    std::uint32_t totalActive = 0;
    std::uint32_t totalQueued = 0;
    for (const auto& downstream : m_downstreams)
    {
        if (downstream.handler != nullptr)
        {
            ++connectedDownstreams;
            totalQueueSlotsRemaining += downstream.queueSlotsRemaining;
            totalTaskCapacity += downstream.totalTaskCapacity;
            totalTasksInSystem += downstream.totalTasksInSystem;
            totalAvailableCapacity += DownstreamAvailableCapacity(downstream);
            totalActive += downstream.activeCount;
            totalQueued += downstream.queuedCount;
        }
    }

    RUNTIME_CORE_STC_INFO_LOG("[inferloop-agent] rx={}, tx={}, drop={}, inflight={}, queued={}, downstreams={}/{}, serverActive={}, serverQueued={}, totalTasks={}/{}, queueSlotsRemaining={}, availCap={}, gateClosed={}, gateClose={}, gateOpen={}",
                              m_rx,
                              m_tx,
                              m_drop,
                              m_reqToHandler.size(),
                              m_waitingRequests.size(),
                              connectedDownstreams,
                              m_downstreams.size(),
                              totalActive,
                              totalQueued,
                              totalTasksInSystem,
                              totalTaskCapacity,
                              totalQueueSlotsRemaining,
                              totalAvailableCapacity,
                              m_gateClosed ? "true" : "false",
                              m_creditGateCloseCount,
                              m_creditGateOpenCount);
    m_rx = 0;
    m_tx = 0;
    m_drop = 0;
}
