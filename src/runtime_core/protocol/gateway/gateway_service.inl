// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/protocol/gateway/gateway_service_msg.h"

template <typename GATEWAY_SERVICE_TYPE>
template <typename GATEWAY_MSG_TYPE>
std::size_t runtime::GatewayService<GATEWAY_SERVICE_TYPE>::GatewayMsgEncoder<GATEWAY_MSG_TYPE>::EncodeMsg(char* msgBuf, std::size_t msgBufLen, GATEWAY_MSG_TYPE& rChannelMsg) noexcept
{
    std::size_t payloadSize = 0;
    rChannelMsg.getSerializedSize(payloadSize);

    runtime::GatewayProtServiceMsg msg(payloadSize, GATEWAY_MSG_TYPE::MSG_TYPE);
    const std::size_t totalSize = payloadSize + GatewayProtServiceMsg::K_MESSAGE_HEAD_SIZE;

    if (RUNTIME_CORE_UNLIKELY(totalSize > msgBufLen || msgBuf == nullptr))
    {
        return totalSize;
    }

    char* buf = msgBuf;
    msg.encode(buf);
    buf += GatewayProtServiceMsg::K_MESSAGE_HEAD_SIZE;
    rChannelMsg.template encodeValue<NetItemEncoder>(buf);

    return totalSize;
}

template <typename GATEWAY_SERVICE_TYPE>
std::int32_t runtime::GatewayService<GATEWAY_SERVICE_TYPE>::OnInit() noexcept
{
    if (GATEWAY_SERVICE_TYPE::OnInit())
    {
        return -1;
    }

    return 0;
}

template <typename GATEWAY_SERVICE_TYPE>
std::int32_t runtime::GatewayService<GATEWAY_SERVICE_TYPE>::OnExit() noexcept
{
    // Parent cleanup is last (exception safety: most-derived to least-derived)
    return GATEWAY_SERVICE_TYPE::OnExit();
}

template <typename GATEWAY_SERVICE_TYPE>
template <typename GATEWAY_MSG_TYPE, typename HANDLER_TYPE>
runtime::SEND_STATUS runtime::GatewayService<GATEWAY_SERVICE_TYPE>::SendGatewayMsg(GATEWAY_MSG_TYPE& msg, HANDLER_TYPE* handler)
{
    // Delegate to base class SendChannelMsg which handles buffer management and encoding via GatewayMsgEncoder
    return this->template SendChannelMsg<GATEWAY_SERVICE_TYPE, GATEWAY_MSG_TYPE, GatewayMsgEncoder, HANDLER_TYPE>(msg, handler);
}
