// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

/**
 * @file json_codec_bind_macros.h
 * @brief JSON codec binding macros for automatic JSON serialization/deserialization.
 *
 * Usage: add JSON_BIND_ATTR(field1, field2, ...) inside a struct to auto-generate
 * JsonBind() serialize/deserialize methods.
 *
 * @warning Template types containing commas MUST be wrapped in parentheses:
 *   - Wrong:  JSON_BIND_ATTR(std::pair<int, int>)
 *   - Right:  JSON_BIND_ATTR((std::pair<int, int>))
 *   - Alternative: use typedef to avoid parentheses
 */

#include "runtime_core/project_macros.h"
#include "runtime_core/codec/json_codec/json_codec.h"

#define JSON_INIT(arg)          runtime::JsonBindAttr(arg);
#define JSON_INIT_FOREACH(...)  RUNTIME_CORE_FOR_EACH(JSON_INIT, __VA_ARGS__)

#define JSON_PP_STRINGIZE(x)    RUNTIME_CORE_PP_STRINGIZE(x)

#define JSON_WRITE(arg) \
    runtime::JsonBindAttr(arg, JSON_PP_STRINGIZE(arg), sizeof(JSON_PP_STRINGIZE(arg)) - 1, pJsonWriter);
#define JSON_WRITE_FOREACH(...) RUNTIME_CORE_FOR_EACH(JSON_WRITE, __VA_ARGS__)

#define JSON_READ(arg)                                                                                    \
    if (flags[json_codec_index]                                                                           \
        && runtime::IsStringEqual(JSON_PP_STRINGIZE(arg), sizeof(JSON_PP_STRINGIZE(arg)) - 1,             \
                                   buf.m_pBuf, buf.m_nLen))                                              \
    {                                                                                                     \
        if (RUNTIME_CORE_UNLIKELY(runtime::K_JSON_DECODE_RESULT_ERROR ==                                  \
                JsonBindAttr(arg, JSON_PP_STRINGIZE(arg), sizeof(JSON_PP_STRINGIZE(arg)) - 1, pJsonReader))) \
        {                                                                                                  \
            return runtime::K_JSON_DECODE_RESULT_ERROR;                                                   \
        }                                                                                                  \
        flags[json_codec_index] = false;                                                                   \
        return 0;                                                                                          \
    }                                                                                                     \
    ++json_codec_index;

#define JSON_READ_FOREACH(...) RUNTIME_CORE_FOR_EACH(JSON_READ, __VA_ARGS__)

#define JSON_CHECK(arg)                                              \
    if (runtime::CheckParamExist(arg, flags[json_codec_index]))      \
    {                                                                \
        return -1;                                                   \
    }                                                                \
    ++json_codec_index;

#define JSON_CHECK_FOREACH(...) RUNTIME_CORE_FOR_EACH(JSON_CHECK, __VA_ARGS__)

#define JSON_BIND_ATTR(...)                                                                              \
    enum                                                                                                 \
    {                                                                                                    \
        EN_JSON_BIND_ATTR_NUM = RUNTIME_CORE_PP_NARG(__VA_ARGS__)                                        \
    };                                                                                                   \
    void JsonBind() noexcept                                                                             \
    {                                                                                                    \
        JSON_INIT_FOREACH(__VA_ARGS__)                                                                   \
    }                                                                                                    \
    void JsonBind(runtime::SJsonWriter* pJsonWriter) noexcept                                            \
    {                                                                                                    \
        JSON_WRITE_FOREACH(__VA_ARGS__)                                                                  \
    }                                                                                                    \
    std::int32_t JsonBind(runtime::SJsonReader* pJsonReader, runtime::SJsonBuf& buf, bool* flags) noexcept \
    {                                                                                                    \
        std::size_t json_codec_index = 0;                                                                \
        JSON_READ_FOREACH(__VA_ARGS__)                                                                   \
        return 1;                                                                                        \
    }                                                                                                    \
    std::int32_t CheckParam(bool* flags) noexcept                                                        \
    {                                                                                                    \
        std::size_t json_codec_index = 0;                                                                \
        JSON_CHECK_FOREACH(__VA_ARGS__)                                                                  \
        return 0;                                                                                        \
    }
