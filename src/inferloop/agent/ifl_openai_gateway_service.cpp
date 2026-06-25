// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "ifl_openai_gateway_service.h"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <iomanip>
#include <new>
#include <sstream>

#include "runtime_core/log.h"

// ─── Construction / lifecycle ──────────────────────────────────────────────

CIflOpenAIGatewayService::CIflOpenAIGatewayService()
    : m_agentAddr(INFERLOOP::AGENT_SERVICE_TYPE, 0)
{
}

std::int32_t CIflOpenAIGatewayService::OnInit() noexcept
{
    RUNTIME_CORE_RUN_INFO_LOG("OpenAI gateway service init, model={}", m_modelName.c_str());
    return runtime::CServerHttpJsonService::OnInit();
}

std::int32_t CIflOpenAIGatewayService::OnExit() noexcept
{
    return runtime::CServerHttpJsonService::OnExit();
}

runtime::ServiceReactor::ChannelHandler*
CIflOpenAIGatewayService::AllocateChannelServiceHandler() noexcept
{
    return new (std::nothrow) runtime::ServiceReactor::ChannelServiceHandler<CIflOpenAIGatewayService>(
        this->getChannelHandler(),
        *this,
        *this);
}

void CIflOpenAIGatewayService::getSubMsgTypeList(std::list<std::uint16_t>& msgTypeList) noexcept
{
    msgTypeList.push_back(INFERLOOP::CTokenMsg::MSG_TYPE);
    msgTypeList.push_back(INFERLOOP::CInferRspMsg::MSG_TYPE);
    runtime::CServerHttpJsonService::getSubMsgTypeList(msgTypeList);
}

void CIflOpenAIGatewayService::processMessage(runtime::Message* message) noexcept
{
    if (message == nullptr)
    {
        return;
    }

    switch (message->getMsgType())
    {
        case INFERLOOP::CTokenMsg::MSG_TYPE:
        {
            INFERLOOP::CTokenMsg decodedMsg;
            if (runtime::decodeMessage(decodedMsg, message) == 0)
            {
                OnMsg(decodedMsg);
            }
            else
            {
                RUNTIME_CORE_RUN_WARNING_LOG("failed to decode token message for OpenAI gateway");
            }
            break;
        }
        case INFERLOOP::CInferRspMsg::MSG_TYPE:
        {
            INFERLOOP::CInferRspMsg decodedMsg;
            if (runtime::decodeMessage(decodedMsg, message) == 0)
            {
                OnMsg(decodedMsg);
            }
            else
            {
                RUNTIME_CORE_RUN_WARNING_LOG("failed to decode inference response for OpenAI gateway");
            }
            break;
        }
        default:
        {
            runtime::CServerHttpJsonService::processMessage(message);
            break;
        }
    }
}

// ─── POST /v1/chat/completions ─────────────────────────────────────────────

std::int32_t CIflOpenAIGatewayService::JsonServiceMessage(
    openai::ChatCompletionRequest& req, const std::uint32_t nSessionID) noexcept
{
    if (!req.messages.has_value() || req.messages->empty())
    {
        return SendJsonError(nSessionID, 400, "messages array is required", "invalid_request_error");
    }

    // Build a rough prompt-token count from the last message length
    std::size_t promptChars = 0;
    for (const auto& m : *req.messages)
    {
        if (m.content.has_value())
        {
            promptChars += m.content->size();
        }
    }
    const std::uint32_t promptTokenEst = static_cast<std::uint32_t>((promptChars + 3) / 4);
    const std::int32_t maxTokens = req.max_tokens.value_or(256);

    const std::uint64_t internalReqId = m_nextReqId++;
    const std::string chatId = MakeRequestId();

    // Register the pending HTTP session BEFORE sending to agent
    PendingHttpSession sess;
    sess.httpSessionID    = nSessionID;
    sess.streaming        = req.stream.value_or(false);
    sess.model            = (!req.model.has_value() || req.model->empty()) ? m_modelName : *req.model;
    sess.requestId        = chatId;
    sess.promptTokens     = static_cast<std::int32_t>(promptTokenEst);
    sess.completionTokens = 0;
    m_pendingSessions[internalReqId] = std::move(sess);

    RUNTIME_CORE_RUN_INFO_LOG("OpenAI gateway request session={}, requestId={}, stream={}, maxTokens={}",
                              nSessionID,
                              internalReqId,
                              req.stream.value_or(false) ? 1 : 0,
                              maxTokens);

    if (sess.streaming)
    {
        m_tokenBuffers.erase(internalReqId);
        if (StartSseStream(nSessionID) != 0)
        {
            m_pendingSessions.erase(internalReqId);
            return SendJsonError(nSessionID, 500, "failed to start event stream");
        }
    }
    else
    {
        m_tokenBuffers[internalReqId].clear();
    }

    // Forward the request to CIflAgentService via SendMsg
    INFERLOOP::CInferReqMsg agentReq;
    agentReq.m_requestId      = internalReqId;
    agentReq.m_maxNewTokens   = static_cast<std::uint32_t>(maxTokens > 0 ? maxTokens : 256);
    agentReq.m_promptTokens   = promptTokenEst;
    agentReq.m_deadlineBudgetUs = 0;
    {
        using namespace std::chrono;
        agentReq.m_submitTsUs = static_cast<std::uint64_t>(
            duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count());
    }

    if (this->SendMsg(agentReq, m_agentAddr) != 0)
    {
        m_pendingSessions.erase(internalReqId);
        m_tokenBuffers.erase(internalReqId);
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to send CInferReqMsg to agent, reqId={}", internalReqId);
        return SendJsonError(nSessionID, 503, "Inference backend unavailable", "service_unavailable");
    }

    return 0;
}

// ─── Streaming token callback ──────────────────────────────────────────────

std::int32_t CIflOpenAIGatewayService::OnMsg(INFERLOOP::CTokenMsg& tok) noexcept
{
    auto it = m_pendingSessions.find(tok.m_requestId);
    if (it == m_pendingSessions.end()) { return 0; }

    PendingHttpSession& sess = it->second;

    const std::string token(tok.m_tokenText.c_str(), tok.m_tokenText.size());
    if (!token.empty())
    {
        ++sess.completionTokens;
    }
    const bool isLast = (tok.m_isLast != 0);
    RUNTIME_CORE_RUN_INFO_LOG("OpenAI gateway token requestId={}, session={}, isLast={}, len={}",
                              tok.m_requestId,
                              sess.httpSessionID,
                              isLast ? 1 : 0,
                              token.size());

    if (sess.streaming)
    {
        SendStreamChunk(sess, token, false);
        if (isLast)
        {
            SendStreamChunk(sess, "", true);  // finish_reason = stop
            m_pendingSessions.erase(it);
            m_tokenBuffers.erase(tok.m_requestId);
        }
    }
    else
    {
        m_tokenBuffers[tok.m_requestId] += token;
        if (isLast)
        {
            SendFullResponse(sess, m_tokenBuffers[tok.m_requestId]);
            m_pendingSessions.erase(it);
            m_tokenBuffers.erase(tok.m_requestId);
        }
    }
    return 0;
}

// ─── Final inference response (status/metrics) ────────────────────────────

std::int32_t CIflOpenAIGatewayService::OnMsg(INFERLOOP::CInferRspMsg& rsp) noexcept
{
    auto it = m_pendingSessions.find(rsp.m_requestId);
    if (it == m_pendingSessions.end()) { return 0; }

    if (rsp.m_statusCode != INFERLOOP::EN_STATUS_OK)
    {
        const int httpStatus = (rsp.m_statusCode == INFERLOOP::EN_STATUS_QUEUE_TIMEOUT
                                || rsp.m_statusCode == INFERLOOP::EN_STATUS_DEADLINE_EXCEEDED)
                               ? 503 : 500;
        SendJsonError(it->second.httpSessionID, httpStatus,
                      INFERLOOP::InferStatusName(rsp.m_statusCode));
        m_pendingSessions.erase(it);
        m_tokenBuffers.erase(rsp.m_requestId);
    }
    else
    {
        PendingHttpSession& sess = it->second;
        const std::int32_t targetTokens =
            rsp.m_tokenCount > 0 ? static_cast<std::int32_t>(rsp.m_tokenCount) : sess.completionTokens;

        if (sess.streaming)
        {
            while (sess.completionTokens < targetTokens)
            {
                ++sess.completionTokens;
                SendStreamChunk(sess, " token", false);
            }
            SendStreamChunk(sess, "", true);
        }
        else
        {
            auto& text = m_tokenBuffers[rsp.m_requestId];
            while (sess.completionTokens < targetTokens)
            {
                ++sess.completionTokens;
                text += " token";
            }
            SendFullResponse(sess, text);
        }
        m_pendingSessions.erase(it);
        m_tokenBuffers.erase(rsp.m_requestId);
    }
    return 0;
}

// ─── Helpers ──────────────────────────────────────────────────────────────

std::string CIflOpenAIGatewayService::MakeRequestId() noexcept
{
    std::uint64_t id = m_nextReqId;
    std::array<char, 32> buf{};
    std::snprintf(buf.data(), buf.size(), "chatcmpl-%016llx",
                  static_cast<unsigned long long>(id));
    return std::string(buf.data());
}

std::int32_t CIflOpenAIGatewayService::SendJsonError(
    std::uint32_t sessionID, int httpStatus,
    const std::string& msg, const std::string& type) noexcept
{
    openai::ErrorResponse err;
    err.error.message = msg;
    err.error.type    = type;
    err.error.code    = std::to_string(httpStatus);
    return this->SendHttpJsonResponse(err, sessionID, static_cast<std::uint32_t>(httpStatus));
}

std::int32_t CIflOpenAIGatewayService::SendStreamChunk(
    const PendingHttpSession& sess,
    const std::string& tokenText, const bool isLast) noexcept
{
    openai::ChatCompletionChunk chunk;
    chunk.id     = sess.requestId;
    chunk.object = "chat.completion.chunk";
    chunk.model  = sess.model;
    {
        chunk.created = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    }

    openai::ChatStreamChoice choice;
    choice.index = 0;
    if (isLast)
    {
        choice.finish_reason = "stop";
    }
    else
    {
        choice.delta.content = tokenText;
    }
    chunk.choices.push_back(std::move(choice));

    // Encode chunk JSON and send it through the HTTP SSE helper.
    runtime::SJsonWriter* pWriter = runtime::JsonEncodeEx(chunk);
    if (!pWriter)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to encode stream chunk for session {}", sess.httpSessionID);
        return -1;
    }

    const std::size_t jsonLen = (pWriter->m_nCurrentPos > 0) ? (pWriter->m_nCurrentPos - 1) : 0;
    const std::int32_t pushResult = PushSseEvent(sess.httpSessionID, pWriter->m_pBuffer, jsonLen);
    runtime::JsonWriterFree(pWriter);

    if (pushResult != 0)
    {
        return pushResult;
    }

    return isLast ? EndSseStream(sess.httpSessionID) : 0;
}

std::int32_t CIflOpenAIGatewayService::SendFullResponse(
    const PendingHttpSession& sess, const std::string& fullText) noexcept
{
    openai::ChatCompletionResponse resp;
    resp.id     = sess.requestId;
    resp.object = "chat.completion";
    resp.model  = sess.model;
    resp.created = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();

    openai::ChatCompletionChoice choice;
    choice.index             = 0;
    choice.message.role      = "assistant";
    choice.message.content   = fullText;
    choice.finish_reason     = "stop";
    resp.choices.push_back(std::move(choice));

    resp.usage.prompt_tokens     = sess.promptTokens;
    resp.usage.completion_tokens = sess.completionTokens;
    resp.usage.total_tokens      = sess.promptTokens + sess.completionTokens;

    return this->SendHttpJsonResponse(resp, sess.httpSessionID, 200);
}
