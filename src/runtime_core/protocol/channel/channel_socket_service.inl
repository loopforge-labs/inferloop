// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

template <typename SERVICE_TYPE, typename MESSAGE_TYPE, template <typename MESSAGE_TYPE_PARAM> class MESSAGE_ENCODER_TYPE, typename HANDLER_TYPE>
runtime::SEND_STATUS runtime::ChannelSocketService::SendChannelMsg(MESSAGE_TYPE& rChannelMsg, HANDLER_TYPE* channelHandler) noexcept
{
    // Decoupled buffer management (snprintf style)
    // 1. Try to encode (or just calculate size)
    std::size_t msgSize = MESSAGE_ENCODER_TYPE<MESSAGE_TYPE>::EncodeMsg(m_msgBuffer, m_msgBufferLen, rChannelMsg);
    
    // 2. Check if buffer was too small
    if (msgSize > m_msgBufferLen)
    {
        // 3. Resize buffer
        if (RUNTIME_CORE_UNLIKELY(!this->EnsureBufferSize(msgSize)))
        {
            return SEND_STATUS::kEncodeFailed; // Alloc failed
        }
        
        // 4. Retry encoding with sufficient buffer
        msgSize = MESSAGE_ENCODER_TYPE<MESSAGE_TYPE>::EncodeMsg(m_msgBuffer, m_msgBufferLen, rChannelMsg);
    }

    if (RUNTIME_CORE_LIKELY(msgSize > 0 && msgSize <= m_msgBufferLen))
    {
        return channelHandler->SendHandlerMessage(m_msgBuffer, msgSize);
    }

    return SEND_STATUS::kEncodeFailed;
}

template <typename SERVICE_TYPE, typename MESSAGE_TYPE, template <typename MESSAGE_TYPE_PARAM> class MESSAGE_ENCODER_TYPE, typename HANDLER_TYPE>
runtime::SEND_STATUS runtime::ChannelSocketService::SendChannelMsg_n(MESSAGE_TYPE& rChannelMsg, HANDLER_TYPE* channelHandler) noexcept
{
    // Decoupled buffer management (snprintf style)
    std::size_t msgSize = MESSAGE_ENCODER_TYPE<MESSAGE_TYPE>::EncodeMsg(m_msgBuffer, m_msgBufferLen, rChannelMsg);
    
    if (msgSize > m_msgBufferLen)
    {
        if (RUNTIME_CORE_UNLIKELY(!this->EnsureBufferSize(msgSize)))
        {
            return SEND_STATUS::kEncodeFailed;
        }
        msgSize = MESSAGE_ENCODER_TYPE<MESSAGE_TYPE>::EncodeMsg(m_msgBuffer, m_msgBufferLen, rChannelMsg);
    }

    if (RUNTIME_CORE_LIKELY(msgSize > 0 && msgSize <= m_msgBufferLen))
    {
        // Use the actual encoded message size; success when all bytes are sent
        return runtime::socket::Send_n(m_msgBuffer, msgSize, channelHandler->getSocketView()) == static_cast<runtime::socket::s_size_t>(msgSize)
            ? SEND_STATUS::kSucceed
            : SEND_STATUS::kEncodeFailed;
    }

    return SEND_STATUS::kEncodeFailed;
}