// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "runtime_core/codec/json_codec/json_codec_bind_macros.h"

namespace openai
{
    struct ChatMessage
    {
        std::string role;
        std::string content;

        JSON_BIND_ATTR(role, content)
    };

    struct ChatCompletionRequestMessage
    {
        std::optional<std::string> role;
        std::optional<std::string> content;

        JSON_BIND_ATTR(role, content)
    };

    struct ChatCompletionRequest
    {
        std::optional<std::string> model;
        std::optional<std::vector<ChatCompletionRequestMessage>> messages;
        std::optional<std::int32_t> max_tokens;
        std::optional<bool> stream;
        std::optional<double> temperature;

        JSON_BIND_ATTR(model, messages, max_tokens, stream, temperature)
    };

    struct ChatCompletionChoice
    {
        std::int32_t index{0};
        ChatMessage message;
        std::string finish_reason;

        JSON_BIND_ATTR(index, message, finish_reason)
    };

    struct ChatCompletionUsage
    {
        std::int32_t prompt_tokens{0};
        std::int32_t completion_tokens{0};
        std::int32_t total_tokens{0};

        JSON_BIND_ATTR(prompt_tokens, completion_tokens, total_tokens)
    };

    struct ChatCompletionResponse
    {
        std::string id;
        std::string object;
        std::int64_t created{0};
        std::string model;
        std::vector<ChatCompletionChoice> choices;
        ChatCompletionUsage usage;

        JSON_BIND_ATTR(id, object, created, model, choices, usage)
    };

    struct ChatDelta
    {
        std::string role;
        std::string content;

        JSON_BIND_ATTR(role, content)
    };

    struct ChatStreamChoice
    {
        std::int32_t index{0};
        ChatDelta delta;
        std::string finish_reason;

        JSON_BIND_ATTR(index, delta, finish_reason)
    };

    struct ChatCompletionChunk
    {
        std::string id;
        std::string object;
        std::int64_t created{0};
        std::string model;
        std::vector<ChatStreamChoice> choices;

        JSON_BIND_ATTR(id, object, created, model, choices)
    };

    struct ErrorDetail
    {
        std::string message;
        std::string type;
        std::string code;

        JSON_BIND_ATTR(message, type, code)
    };

    struct ErrorResponse
    {
        ErrorDetail error;

        JSON_BIND_ATTR(error)
    };

    struct ModelInfo
    {
        std::string id;
        std::string object;
        std::int64_t created{0};
        std::string owned_by;

        JSON_BIND_ATTR(id, object, created, owned_by)
    };

    struct ModelList
    {
        std::string object;
        std::vector<ModelInfo> data;

        JSON_BIND_ATTR(object, data)
    };
} // namespace openai

#define OPENAI_CHAT_COMPLETIONS_URL  "/v1/chat/completions"
#define OPENAI_MODELS_URL            "/v1/models"
#define OPENAI_HEALTH_URL            "/health"
