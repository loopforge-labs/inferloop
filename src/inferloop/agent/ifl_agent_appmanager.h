// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/app_manager.h"
#include "common/ifl_inferloop_id_def.h"

class CIflAgentService;
class CIflOpenAIGatewayService;

namespace runtime
{
    class CHttpSyncAcceptor;
    class CHttpsSyncAcceptor;
    class CServerHttpDispatcher;
} // namespace runtime

class CIflAgentAppManager final : public runtime::AppManager
{
public:
    static constexpr std::uint16_t kNodeType = INFERLOOP::AGENT_NODE_TYPE;

protected:
    std::int32_t OnInit() noexcept override;
    std::int32_t OnExit() noexcept override;

private:
    CIflAgentService* m_agentService{nullptr};
    runtime::CServerHttpDispatcher* m_httpDispatcher{nullptr};
    CIflOpenAIGatewayService* m_gatewayService{nullptr};
    runtime::CHttpSyncAcceptor* m_httpAcceptor{nullptr};
    runtime::CHttpsSyncAcceptor* m_httpsAcceptor{nullptr};
};
