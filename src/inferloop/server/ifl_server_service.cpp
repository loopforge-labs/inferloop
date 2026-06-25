// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/app_manager.h"
#include "runtime_core/configure/configure.h"
#include "runtime_core/dispatcher/dispatcher_center.h"
#include "runtime_core/log.h"
#include "runtime_core/message_encoding/decode_context.h"
#include "runtime_core/os/os_time.h"
#include "runtime_core/outbound_message.h"
#include "runtime_core/protocol/gateway/gateway_service_msg.h"

#include "ifl_infer_scheduler.h"
#include "ifl_server_service.h"

namespace
{
    class CServerListenCfg
    {
    public:
        CFG_BIND_ATTR(listen_ip, listen_port, type)
        runtime::RuntimeString listen_ip{"0.0.0.0"};
        std::int32_t listen_port{6001};
        runtime::RuntimeString type{"tcp"};
    };
} // namespace

CIflServerService::CIflServerService()
    : m_acceptor(*this)
    , m_reportTimer(*this)
{
}

typename runtime::GatewayClientServerService::ChannelHandler*
CIflServerService::AllocateChannelServiceHandler() noexcept
{
    return new (std::nothrow) runtime::ServiceReactor::ChannelServiceHandler<CIflServerService>(
        this->getChannelHandler(),
        *this,
        *this);
}

void CIflServerService::getSubMsgTypeList(std::list<std::uint16_t>& msgTypeList) noexcept
{
    msgTypeList.push_back(INFERLOOP::CGpuCompleteMsg::MSG_TYPE);
    msgTypeList.push_back(INFERLOOP::CGpuFirstTokenMsg::MSG_TYPE);
    runtime::GatewayClientServerService::getSubMsgTypeList(msgTypeList);
}

void CIflServerService::processMessage(runtime::Message* message) noexcept
{
    if (message == nullptr)
    {
        return;
    }

    switch (message->getMsgType())
    {
        case INFERLOOP::CGpuCompleteMsg::MSG_TYPE:
        {
            INFERLOOP::CGpuCompleteMsg decodedMsg;
            if (runtime::decodeMessage(decodedMsg, message) == 0)
            {
                OnGpuCompleteMsg(decodedMsg);
            }
            else
            {
                RUNTIME_CORE_RUN_WARNING_LOG("[inferloop-net] failed to decode gpu complete message");
            }
            break;
        }
        case INFERLOOP::CGpuFirstTokenMsg::MSG_TYPE:
        {
            INFERLOOP::CGpuFirstTokenMsg decodedMsg;
            if (runtime::decodeMessage(decodedMsg, message) == 0)
            {
                OnGpuFirstTokenMsg(decodedMsg);
            }
            else
            {
                RUNTIME_CORE_RUN_WARNING_LOG("[inferloop-net] failed to decode gpu first-token message");
            }
            break;
        }
        default:
        {
            runtime::GatewayClientServerService::processMessage(message);
            break;
        }
    }
}

runtime::SMessageParseResult CIflServerService::OnParseMessage(
    char* buffer,
    const std::size_t bufferLen,
    CServerHandler* handler) noexcept
{
    runtime::SMessageParseResult parseResult;
    runtime::GatewayProtServiceMsg header;
    if (!runtime::GatewayParseHeaderAndCheckSize(buffer, bufferLen, header, parseResult))
    {
        return parseResult;
    }

    runtime::DecodeContext cxt(
        buffer + runtime::GatewayProtServiceMsg::K_MESSAGE_HEAD_SIZE,
        bufferLen - runtime::GatewayProtServiceMsg::K_MESSAGE_HEAD_SIZE);

    switch (header.getMsgType())
    {
        case INFERLOOP::CInferReqMsg::MSG_TYPE:
        {
            INFERLOOP::CInferReqMsg msg;
            if (msg.decodeValue<runtime::NetItemDecoder>(cxt) != 0)
            {
                RUNTIME_CORE_RUN_ERROR_LOG("[inferloop-net] decode error, message type={}",
                                           static_cast<std::uint16_t>(INFERLOOP::CInferReqMsg::MSG_TYPE));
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
            RUNTIME_CORE_RUN_ERROR_LOG("[inferloop-net] unsupported gateway message type={}",
                                       header.getMsgType());
            parseResult.m_status = runtime::PARSE_STATUS::kFailure;
            return parseResult;
        }
    }

    parseResult.m_status = runtime::PARSE_STATUS::kSuccess;
    return parseResult;
}

std::int32_t CIflServerService::OnInit() noexcept
{
    this->setAffinity();
    if (runtime::GatewayClientServerService::OnInit() != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[inferloop-net] base init failed");
        return -1;
    }

    CServerListenCfg listenCfg;
    (void)runtime::Config::getProfileNode("inferloop_server", listenCfg);

    const runtime::PROT_TYPE protType = runtime::AppManager::Instance()->getProtType(listenCfg.type);
    if (protType == runtime::PROT_TYPE::kUnknown)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[inferloop-net] unknown protocol type");
        return -1;
    }

    if (m_acceptor.Open(listenCfg.listen_ip,
                        static_cast<std::uint16_t>(listenCfg.listen_port),
                        protType) != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[inferloop-net] listen failed on {}:{}",
                                   listenCfg.listen_ip.c_str(),
                                   listenCfg.listen_port);
        return -1;
    }

    (void)EnsureQueueCapacity();

    if (this->setTimer(&m_reportTimer, 1, 1) != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[inferloop-net] failed to arm report timer");
        return -1;
    }

    RUNTIME_CORE_RUN_INFO_LOG("[inferloop-net] ready, listen={}:{}, budgetInit={}, deviceId={}, maxQueueSlots={}",
                              listenCfg.listen_ip.c_str(),
                              listenCfg.listen_port,
                              m_budgetInitialized ? 1 : 0,
                              m_boundDeviceId,
                              m_maxQueueSlots);
    return 0;
}

std::int32_t CIflServerService::OnExit() noexcept
{
    this->CancelTimer(&m_reportTimer);
    m_acceptor.Close();

    for (auto* handler : m_upHandlers)
    {
        if (handler != nullptr)
        {
            this->ReleaseHandler(handler);
        }
    }
    m_upHandlers.clear();
    m_inflightHandlers.clear();

    return runtime::GatewayClientServerService::OnExit();
}

bool CIflServerService::ResolveCudaService() noexcept
{
    if (m_pCudaService != nullptr)
    {
        return true;
    }

    runtime::TaskInterface* task =
        runtime::DispatcherCenter::Instance().getTask(INFERLOOP::INFER_SCHEDULER_TYPE, this->getTaskID());
    if (task == nullptr)
    {
        return false;
    }

    m_pCudaService = static_cast<CIflInferScheduler*>(task);
    return true;
}

bool CIflServerService::EnsureQueueCapacity() noexcept
{
    if (m_budgetInitialized)
    {
        return true;
    }
    if (!ResolveCudaService())
    {
        return false;
    }

    m_boundDeviceId = m_pCudaService->GetBoundDeviceId();
    m_maxQueueSlots = m_pCudaService->GetMaxCachedJobs();
    m_maxTotalTasks = m_pCudaService->GetMaxTotalTasks();
    m_queueCapacityResolved = true;

    if (m_maxQueueSlots == 0 || m_maxTotalTasks == 0)
    {
        return false;
    }

    m_budgetInitialized = true;
    BroadcastBootstrapCredit();
    RUNTIME_CORE_RUN_INFO_LOG("[inferloop-net] queue capacity initialized, deviceId={}, maxQueueSlots={}, maxTotalTasks={}",
                              m_boundDeviceId,
                              m_maxQueueSlots,
                              m_maxTotalTasks);
    return true;
}

void CIflServerService::SendBootstrapCredit(CServerHandler* handler) noexcept
{
    if (handler == nullptr || !m_budgetInitialized)
    {
        return;
    }
    const bool hasCudaService = ResolveCudaService();

    const std::uint32_t slotsRemaining =
        (hasCudaService && m_pCudaService->GetMaxCachedJobs() > m_pCudaService->GetCachedJobCount())
            ? (m_pCudaService->GetMaxCachedJobs() - m_pCudaService->GetCachedJobCount())
            : 0U;
    const std::uint32_t totalTaskCapacity =
        hasCudaService ? m_pCudaService->GetMaxTotalTasks() : m_maxTotalTasks;
    const std::uint32_t totalTasksInSystem =
        hasCudaService ? m_pCudaService->GetTotalTaskCount() : 0U;
    const std::uint32_t activeCount =
        hasCudaService ? m_pCudaService->GetActiveJobCount() : 0U;
    const std::uint32_t queuedCount =
        hasCudaService ? m_pCudaService->GetCachedJobCount() : 0U;

    INFERLOOP::CServerCreditMsg creditMsg;
    creditMsg.m_maxQueueSlots = m_maxQueueSlots;
    creditMsg.m_queueSlotsRemaining = slotsRemaining;
    creditMsg.m_totalTaskCapacity = totalTaskCapacity;
    creditMsg.m_totalTasksInSystem = totalTasksInSystem;
    creditMsg.m_lastDecodeStepUs = hasCudaService ? m_pCudaService->GetLastDecodeStepUs() : 0;
    creditMsg.m_activeCount = activeCount;
    creditMsg.m_queuedCount = queuedCount;
    (void)this->SendGatewayMsg(creditMsg, handler);
}

void CIflServerService::BroadcastBootstrapCredit() noexcept
{
    if (!m_budgetInitialized)
    {
        return;
    }

    for (auto* handler : m_upHandlers)
    {
        SendBootstrapCredit(handler);
    }
}

void CIflServerService::SendImmediateFailure(
    const std::uint64_t requestId,
    const std::uint64_t admitTsUs,
    CServerHandler* handler,
    const std::int32_t statusCode) noexcept
{
    if (handler == nullptr)
    {
        return;
    }

    INFERLOOP::CInferRspMsg rsp;
    rsp.m_requestId = requestId;
    rsp.m_statusCode = statusCode;
    rsp.m_admitTsUs = admitTsUs;
    rsp.m_ttftUs = 0;
    rsp.m_e2eUs = 0;
    if (ResolveCudaService())
    {
        const std::uint32_t queued = m_pCudaService->GetCachedJobCount();
        rsp.m_queueSlotsRemaining =
            (m_pCudaService->GetMaxCachedJobs() > queued)
                ? (m_pCudaService->GetMaxCachedJobs() - queued)
                : 0U;
        rsp.m_totalTaskCapacity = m_pCudaService->GetMaxTotalTasks();
        rsp.m_totalTasksInSystem = m_pCudaService->GetTotalTaskCount();
        rsp.m_lastDecodeStepUs = m_pCudaService->GetLastDecodeStepUs();
        rsp.m_activeCount = m_pCudaService->GetActiveJobCount();
        rsp.m_queuedCount = queued;
    }
    (void)this->SendGatewayMsg(rsp, handler);
}

std::int32_t CIflServerService::OnGatewayMsg(
    INFERLOOP::CInferReqMsg& req,
    CServerHandler* handler) noexcept
{
    ++m_rx;

    const std::uint64_t admitTsUs = runtime::socket::SteadyClockUs();
    if (!EnsureQueueCapacity())
    {
        SendImmediateFailure(req.m_requestId, admitTsUs, handler, INFERLOOP::EN_STATUS_SEND_FAIL);
        return 0;
    }

    INFERLOOP::CGpuSubmitMsg submitMsg;
    submitMsg.m_requestId = req.m_requestId;
    submitMsg.m_maxNewTokens = req.m_maxNewTokens;
    submitMsg.m_promptTokens = req.m_promptTokens;
    submitMsg.m_submitTsUs = (req.m_submitTsUs > 0) ? req.m_submitTsUs : admitTsUs;
    const std::uint32_t normalizedPromptTokens =
        (req.m_promptTokens > 0) ? req.m_promptTokens : 256U;
    const std::uint32_t normalizedMaxNewTokens =
        (req.m_maxNewTokens > 0) ? req.m_maxNewTokens : 16U;
    submitMsg.m_reservedTokens = normalizedPromptTokens + normalizedMaxNewTokens;
    submitMsg.m_reservedKvBytes = 0;
    if (m_pCudaService != nullptr)
    {
        submitMsg.m_reservedKvBytes =
            static_cast<std::uint64_t>(submitMsg.m_reservedTokens)
            * m_pCudaService->GetKvBytesPerToken();
    }
    submitMsg.m_srcServiceType = EN_SERVICE_TYPE;
    submitMsg.m_srcServiceId = this->getTaskID();
    submitMsg.m_deadlineBudgetUs = req.m_deadlineBudgetUs;

    if (runtime::sendMessage(submitMsg, INFERLOOP::INFER_SCHEDULER_TYPE, this->getTaskID()) != 0)
    {
        SendImmediateFailure(req.m_requestId, admitTsUs, handler, INFERLOOP::EN_STATUS_SEND_FAIL);
        return 0;
    }

    m_inflightHandlers[req.m_requestId] = {handler, admitTsUs};
    ++m_dispatches;
    return 0;
}

void CIflServerService::OnGpuCompleteMsg(INFERLOOP::CGpuCompleteMsg& msg) noexcept
{
    auto it = m_inflightHandlers.find(msg.m_requestId);
    if (it == m_inflightHandlers.end())
    {
        return;
    }

    CServerHandler* handler = it->second.handler;
    const std::uint64_t admitTsUs = it->second.admitTsUs;
    m_inflightHandlers.erase(it);
    ++m_completed;

    INFERLOOP::CInferRspMsg rsp;
    rsp.m_requestId = msg.m_requestId;
    rsp.m_statusCode = msg.m_statusCode;
    rsp.m_admitTsUs = admitTsUs;
    rsp.m_ttftUs = msg.m_ttftUs;
    rsp.m_e2eUs = msg.m_e2eUs;
    rsp.m_tokenCount = msg.m_tokenCount;
    rsp.m_itlUs = msg.m_itlUs;
    rsp.m_lastDecodeStepUs = msg.m_lastDecodeStepUs;
    rsp.m_queueSlotsRemaining = msg.m_queueSlotsRemaining;
    rsp.m_totalTaskCapacity = msg.m_totalTaskCapacity;
    rsp.m_totalTasksInSystem = msg.m_totalTasksInSystem;
    rsp.m_activeCount = msg.m_activeCount;
    rsp.m_queuedCount = msg.m_queuedCount;
    if (handler != nullptr)
    {
        (void)this->SendGatewayMsg(rsp, handler);
    }
}

void CIflServerService::OnGpuFirstTokenMsg(INFERLOOP::CGpuFirstTokenMsg& msg) noexcept
{
    auto it = m_inflightHandlers.find(msg.m_requestId);
    if (it == m_inflightHandlers.end() || it->second.handler == nullptr)
    {
        return;
    }

    INFERLOOP::CTokenMsg tok;
    tok.m_requestId = msg.m_requestId;
    tok.m_isLast = 0;
    tok.m_ttftUs = 0;
    (void)this->SendGatewayMsg(tok, it->second.handler);
}

void CIflServerService::OnChannelAccept(const runtime::socket::handle_type handle) noexcept
{
    OnAccept(handle);
}

void CIflServerService::OnAccept(const runtime::socket::handle_type handle) noexcept
{
    constexpr std::uint32_t kRecvBuf = 1024U;
    const int recvBufSize = static_cast<int>(kRecvBuf);

    CServerHandler* handler = nullptr;
    const std::int32_t ret =
        runtime::CreateAndRegisterIflServerHandler<CIflServerService, runtime::CIflChannelServerServiceHandler>(
            handler,
            *this,
            handle,
            this->AllocHandleID(),
            kRecvBuf);
    if (ret != 0)
    {
        runtime::socket::CloseSocket(handle);
        return;
    }

    m_upHandlers.insert(handler);
    (void)runtime::socket::setSockOpt(handle, SOL_SOCKET, SO_SNDBUF, &recvBufSize, sizeof(recvBufSize));
    (void)runtime::socket::setSockOpt(handle, SOL_SOCKET, SO_RCVBUF, &recvBufSize, sizeof(recvBufSize));

    const bool budgetWasInitialized = m_budgetInitialized;
    if (EnsureQueueCapacity() && budgetWasInitialized)
    {
        SendBootstrapCredit(handler);
    }

    RUNTIME_CORE_RUN_INFO_LOG("[inferloop-net] agent connected");
}

void CIflServerService::OnServiceNetworkError(CServerHandler* handler)
{
    if (handler == nullptr)
    {
        return;
    }

    for (auto& [requestId, inflight] : m_inflightHandlers)
    {
        (void)requestId;
        if (inflight.handler == handler)
        {
            inflight.handler = nullptr;
        }
    }

    (void)m_upHandlers.erase(handler);
    this->ReleaseHandler(handler);
    RUNTIME_CORE_RUN_WARNING_LOG("[inferloop-net] agent disconnected");
}

void CIflServerService::OnTimeout([[maybe_unused]] CReportTimerHandler* timerHandler)
{
    RUNTIME_CORE_STC_INFO_LOG("[inferloop-net] rx={}, completed={}, inflight={}, maxQueueSlots={}, dispatches={}",
                              m_rx,
                              m_completed,
                              m_inflightHandlers.size(),
                              m_maxQueueSlots,
                              m_dispatches);
    m_rx = 0;
    m_completed = 0;
    m_dispatches = 0;
}
