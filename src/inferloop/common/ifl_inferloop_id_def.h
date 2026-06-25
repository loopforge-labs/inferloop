// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstdint>

#include "runtime_core/comm_def.h"

namespace INFERLOOP
{
    enum : std::uint16_t
    {
        AGENT_NODE_TYPE = runtime::kUserTaskTypeBase + 80,
        SERVER_NODE_TYPE,
        CLIENT_NODE_TYPE,

        HTTP_ACCEPTOR_TYPE,
        AGENT_SERVICE_TYPE,
        SERVER_SERVICE_TYPE,
        INFER_SCHEDULER_TYPE,
        CLIENT_SERVICE_TYPE,
        OPENAI_GATEWAY_SERVICE_TYPE,

        MAX_TYPE
    };

    enum : std::uint16_t
    {
        EN_INFER_REQ_MSG = static_cast<std::uint16_t>(runtime::MSG_TYPE::kUserMsgBase) + 3000,
        EN_INFER_RSP_MSG,
        EN_TOKEN_MSG,
        EN_SERVER_CREDIT_MSG,
        EN_GPU_SUBMIT_MSG,
        EN_GPU_COMPLETE_MSG,
        EN_GPU_FIRST_TOKEN_MSG,

        EN_MAX_MSG
    };
} // namespace INFERLOOP
