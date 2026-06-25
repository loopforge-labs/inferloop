// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "ifl_agent_appmanager.h"

#include "runtime_core/configure/configure.h"
#include "runtime_core/container/runtime_string.h"
#include "runtime_core/dispatcher/dispatcher_center.h"
#include "runtime_core/log.h"
#include "runtime_core/protocol/http/http_synch_acceptor.h"
#include "runtime_core/protocol/http/https_synch_acceptor.h"
#include "runtime_core/protocol/http/server_http_dispatcher.h"

#include "ifl_agent_service.h"
#include "ifl_openai_gateway_service.h"

namespace
{
    struct CGatewayCfg
    {
        runtime::RuntimeString listen_ip{"0.0.0.0"};
        std::int32_t listen_port{8080};
        std::int32_t enable_https{0};
        std::int32_t https_port{8443};
        runtime::RuntimeString cert_file;
        runtime::RuntimeString key_file;
        runtime::RuntimeString ca_file;
        runtime::RuntimeString model_name{"inferloop-default"};

        CFG_BIND_ATTR(listen_ip, listen_port, enable_https, https_port, cert_file, key_file, ca_file, model_name)
    };
} // namespace

std::int32_t CIflAgentAppManager::OnInit() noexcept
{
    if (runtime::AppManager::OnInit() != 0)
    {
        return -1;
    }

    // ── 1. Agent service ─────────────────────────────────────────────────
    m_agentService = new (std::nothrow) CIflAgentService;
    if (!m_agentService)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[agent-app] failed to allocate agent service");
        return -1;
    }
    if (runtime::DispatcherCenter::Instance().RegisterTask(
            m_agentService, CIflAgentService::EN_SERVICE_TYPE, 1, true) != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[agent-app] failed to register agent service");
        delete m_agentService;
        m_agentService = nullptr;
        return -1;
    }

    // ── 2. OpenAI-compatible HTTP gateway ────────────────────────────────
    CGatewayCfg cfg;
    (void)runtime::Config::getProfileNode("inferloop_openai_gateway", cfg);

    if (cfg.listen_port <= 0 || cfg.listen_port > 65535)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[agent-app] invalid gateway listen_port={}", cfg.listen_port);
        return -1;
    }
    const auto port = static_cast<std::uint16_t>(cfg.listen_port);
    if (cfg.enable_https != 0 && (cfg.https_port <= 0 || cfg.https_port > 65535))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[agent-app] invalid gateway https_port={}", cfg.https_port);
        return -1;
    }

    // 2a. HTTP dispatcher
    m_httpDispatcher = new (std::nothrow) runtime::CServerHttpDispatcher;
    if (!m_httpDispatcher)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[agent-app] failed to allocate HTTP dispatcher");
        return -1;
    }
    m_httpDispatcher->setTaskType(runtime::EN_SERVER_HTTP_DISPATCHER_TYPE);

    // 2b. Gateway service
    m_gatewayService = new (std::nothrow) CIflOpenAIGatewayService;
    if (!m_gatewayService)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[agent-app] failed to allocate gateway service");
        delete m_httpDispatcher;
        m_httpDispatcher = nullptr;
        return -1;
    }
    m_gatewayService->setTaskType(INFERLOOP::OPENAI_GATEWAY_SERVICE_TYPE);
    m_gatewayService->SetPortNo(port);
    if (!cfg.model_name.isEmpty())
    {
        m_gatewayService->m_modelName = cfg.model_name.c_str();
    }

    m_gatewayService->OnBindJsonProc(true);
    if (m_httpDispatcher->RegisterHttpService(m_gatewayService) != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[agent-app] HTTP dispatcher RegisterHttpService failed");
        delete m_gatewayService;
        delete m_httpDispatcher;
        m_gatewayService = nullptr;
        m_httpDispatcher = nullptr;
        return -1;
    }

    if (runtime::DispatcherCenter::Instance().RegisterTask(
            m_httpDispatcher, runtime::EN_SERVER_HTTP_DISPATCHER_TYPE, 1, true) != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[agent-app] failed to register HTTP dispatcher");
        delete m_gatewayService;
        delete m_httpDispatcher;
        m_gatewayService = nullptr;
        m_httpDispatcher = nullptr;
        return -1;
    }

    if (runtime::DispatcherCenter::Instance().RegisterTask(
            m_gatewayService, INFERLOOP::OPENAI_GATEWAY_SERVICE_TYPE, 1, true) != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[agent-app] failed to register gateway service");
        return -1;
    }

    // 2c. HTTP acceptor
    m_httpAcceptor = new (std::nothrow) runtime::CHttpSyncAcceptor;
    if (!m_httpAcceptor)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[agent-app] failed to allocate HTTP acceptor");
        return -1;
    }
    m_httpAcceptor->setTaskType(INFERLOOP::HTTP_ACCEPTOR_TYPE);
    m_httpAcceptor->SetTaskType(runtime::EN_SERVER_HTTP_DISPATCHER_TYPE);

    if (m_httpAcceptor->Open(cfg.listen_ip, port) != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[agent-app] acceptor Open failed for {}:{}", cfg.listen_ip.c_str(), port);
        delete m_httpAcceptor;
        m_httpAcceptor = nullptr;
        return -1;
    }
    if (runtime::DispatcherCenter::Instance().RegisterTask(
            m_httpAcceptor, INFERLOOP::HTTP_ACCEPTOR_TYPE, 1, true) != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("[agent-app] failed to register HTTP acceptor");
        delete m_httpAcceptor;
        m_httpAcceptor = nullptr;
        return -1;
    }

    if (cfg.enable_https != 0)
    {
        const auto httpsPort = static_cast<std::uint16_t>(cfg.https_port);
        m_httpsAcceptor = new (std::nothrow) runtime::CHttpsSyncAcceptor;
        if (!m_httpsAcceptor)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("[agent-app] failed to allocate HTTPS acceptor");
            return -1;
        }
        m_httpsAcceptor->setTaskType(INFERLOOP::HTTP_ACCEPTOR_TYPE);
        m_httpsAcceptor->SetTaskType(runtime::EN_SERVER_HTTP_DISPATCHER_TYPE);
        m_httpsAcceptor->SetCertificateFiles(cfg.cert_file, cfg.key_file, cfg.ca_file);

        if (m_httpsAcceptor->Open(cfg.listen_ip, httpsPort) != 0)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("[agent-app] HTTPS acceptor Open failed for {}:{}",
                                       cfg.listen_ip.c_str(), httpsPort);
            delete m_httpsAcceptor;
            m_httpsAcceptor = nullptr;
            return -1;
        }
        if (runtime::DispatcherCenter::Instance().RegisterTask(
                m_httpsAcceptor, INFERLOOP::HTTP_ACCEPTOR_TYPE, 2, true) != 0)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("[agent-app] failed to register HTTPS acceptor");
            delete m_httpsAcceptor;
            m_httpsAcceptor = nullptr;
            return -1;
        }
        RUNTIME_CORE_RUN_INFO_LOG("[agent-app] HTTPS gateway enabled on {}:{}",
                                  cfg.listen_ip.c_str(), httpsPort);
    }

    RUNTIME_CORE_RUN_INFO_LOG("[agent-app] agent service + OpenAI gateway ready (http {}:{}, model={})",
                              cfg.listen_ip.c_str(), port, cfg.model_name.c_str());
    return 0;
}

std::int32_t CIflAgentAppManager::OnExit() noexcept
{
    return runtime::AppManager::OnExit();
}
