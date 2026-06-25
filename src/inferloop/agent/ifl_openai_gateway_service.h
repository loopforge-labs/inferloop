// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

/**
 * @file ifl_openai_gateway_service.h
 * @brief OpenAI-compatible HTTP API gateway for InferLoop.
 *
 * Accepts HTTP connections on a configured port, translates OpenAI-style
 * POST /v1/chat/completions requests into internal CInferReqMsg messages,
 * forwards them to CIflAgentService, and streams CTokenMsg responses back
 * as Server-Sent Events (text/event-stream).
 *
 * Implements a subset of the OpenAI Chat Completions API:
 *   POST /v1/chat/completions  — streaming + non-streaming inference
 *   GET  /v1/models            — returns configured model list
 *   GET  /health               — liveness probe
 */

#include <cstdint>
#include <list>
#include <string>
#include <unordered_map>

#include "runtime_core/message_address.h"
#include "runtime_core/protocol/http_json/server_http_json_service.h"

#include "common/ifl_inferloop_id_def.h"
#include "common/ifl_inferloop_msg_def.h"
#include "ifl_openai_gateway_msg.h"

// ─── Gateway service ───────────────────────────────────────────────────────

class CIflOpenAIGatewayService final : public runtime::CServerHttpJsonService
{
public:
    static constexpr std::uint16_t EN_SERVICE_TYPE = INFERLOOP::OPENAI_GATEWAY_SERVICE_TYPE;

    CIflOpenAIGatewayService();

    std::int32_t OnInit() noexcept override;
    std::int32_t OnExit() noexcept override;
    runtime::ServiceReactor::ChannelHandler* AllocateChannelServiceHandler() noexcept override;
    void getSubMsgTypeList(std::list<std::uint16_t>& msgTypeList) noexcept override;
    void processMessage(runtime::Message* message) noexcept;

    // ── HTTP endpoint handlers ─────────────────────────────────────────────
    BEGIN_BIND_SERVER_JSON_MESSAGE
    BIND_SERVER_JSON_MESSAGE(OPENAI_CHAT_COMPLETIONS_URL, openai::ChatCompletionRequest)
    END_BIND_SERVER_JSON_MESSAGE

    std::int32_t JsonServiceMessage(openai::ChatCompletionRequest& req,
                                    std::uint32_t nSessionID) noexcept;

    // ── Internal callbacks: responses arriving from CIflAgentService ───────
    std::int32_t OnMsg(INFERLOOP::CTokenMsg& tok) noexcept;
    std::int32_t OnMsg(INFERLOOP::CInferRspMsg& rsp) noexcept;

    // settable by plugin before Init()
    std::string m_modelName{"inferloop-default"};

private:
    struct PendingHttpSession
    {
        std::uint32_t httpSessionID{0};
        bool streaming{false};
        std::string model;
        std::string requestId;          // "chatcmpl-<hex>"
        std::int32_t promptTokens{0};
        std::int32_t completionTokens{0};
    };

    [[nodiscard]] std::string MakeRequestId() noexcept;
    std::int32_t SendJsonError(std::uint32_t sessionID, int httpStatus,
                               const std::string& msg,
                               const std::string& type = "internal_error") noexcept;

    std::int32_t SendStreamChunk(const PendingHttpSession& sess,
                                  const std::string& tokenText,
                                  bool isLast) noexcept;

    std::int32_t SendFullResponse(const PendingHttpSession& sess,
                                   const std::string& fullText) noexcept;

    // requestId → in-flight HTTP session context
    std::unordered_map<std::uint64_t, PendingHttpSession> m_pendingSessions;

    // accumulated token text for non-streaming responses
    std::unordered_map<std::uint64_t, std::string> m_tokenBuffers;

    runtime::MessageAddress m_agentAddr;   // address of CIflAgentService

    std::uint64_t m_nextReqId{1};          // monotonic counter for m_requestId
};
