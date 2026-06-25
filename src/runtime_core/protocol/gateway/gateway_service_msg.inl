// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

inline runtime::GatewayProtServiceMsg::GatewayProtServiceMsg(const std::size_t msgLength, const std::uint16_t msgType) noexcept
    : m_msgLength(msgLength)
    , m_msgType(msgType)
{
}

inline std::size_t runtime::GatewayProtServiceMsg::getMsgLength() const noexcept
{
    return m_msgLength;
}

inline void runtime::GatewayProtServiceMsg::setMsgLength(const std::size_t msgLength) noexcept
{
    m_msgLength = msgLength;
}

inline std::uint16_t runtime::GatewayProtServiceMsg::getMsgType() const noexcept
{
    return m_msgType;
}

inline void runtime::GatewayProtServiceMsg::setMsgType(const std::uint16_t msgType) noexcept
{
    m_msgType = msgType;
}

inline void runtime::GatewayProtServiceMsg::encode(char* buffer) noexcept
{
    NetItemEncoder::EncodeItem(buffer, m_msgLength);
    RUNTIME_CORE_HTONX(m_msgType);
    std::memcpy(buffer, &m_msgType, sizeof(m_msgType));
}

inline void runtime::GatewayProtServiceMsg::decode(const char* code) noexcept
{
    char* mutableData = const_cast<char*>(code);
    NetItemDecoder::DecodeItemNoReturn(m_msgLength, mutableData);

    std::memcpy(&m_msgType, mutableData, sizeof(m_msgType));
    RUNTIME_CORE_NTOHX(m_msgType);
}
