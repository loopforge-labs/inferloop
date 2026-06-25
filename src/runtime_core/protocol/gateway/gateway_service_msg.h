// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/export.h"

#include "runtime_core/utils/byte_order.h"
#include "runtime_core/message_encoding/serialization_codec.h"
#include "runtime_core/transmit/transmit_common.h"

namespace runtime
{
    class GatewayProtServiceMsg
    {
    public:
        static constexpr std::size_t K_MESSAGE_HEAD_SIZE = sizeof(std::size_t) + sizeof(std::uint16_t);

        GatewayProtServiceMsg() = default;
        GatewayProtServiceMsg(std::size_t msgLength, std::uint16_t msgType) noexcept;

        std::size_t getMsgLength() const noexcept;
        void setMsgLength(std::size_t msgLength) noexcept;

        std::uint16_t getMsgType() const noexcept;
        void setMsgType(std::uint16_t msgType) noexcept;

        void encode(char* buffer) noexcept;
        void decode(const char* code) noexcept;

    private:
        std::size_t m_msgLength;
        std::uint16_t m_msgType;
    };

    RUNTIME_CORE_EXPORT bool GatewayParseHeaderAndCheckSize(
        const char* buffer,
        std::size_t bufferLen,
        GatewayProtServiceMsg& msg,
        SMessageParseResult& parseResult) noexcept;
} // namespace runtime

#include "runtime_core/protocol/gateway/gateway_service_msg.inl"
