// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/protocol/gateway/gateway_service_msg.h"

namespace runtime
{
    bool GatewayParseHeaderAndCheckSize(
        const char* buffer,
        const std::size_t bufferLen,
        GatewayProtServiceMsg& msg,
        SMessageParseResult& parseResult) noexcept
    {
        if (RUNTIME_CORE_UNLIKELY(bufferLen < GatewayProtServiceMsg::K_MESSAGE_HEAD_SIZE))
        {
            parseResult.m_status = PARSE_STATUS::kNotEnoughData;
            parseResult.m_byteCount = static_cast<std::uint32_t>(GatewayProtServiceMsg::K_MESSAGE_HEAD_SIZE - bufferLen);
            return false;
        }

        msg.decode(buffer);

        const std::size_t requiredBytes = GatewayProtServiceMsg::K_MESSAGE_HEAD_SIZE + msg.getMsgLength();
        parseResult.m_byteCount = static_cast<std::uint32_t>(requiredBytes);
        if (RUNTIME_CORE_UNLIKELY(bufferLen < requiredBytes))
        {
            parseResult.m_status = PARSE_STATUS::kNotEnoughData;
            parseResult.m_byteCount -= static_cast<std::uint32_t>(bufferLen);
            return false;
        }

        return true;
    }
} // namespace runtime
