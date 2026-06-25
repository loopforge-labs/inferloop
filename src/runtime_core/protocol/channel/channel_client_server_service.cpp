// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"

#include "runtime_core/log.h"
#include "runtime_core/protocol/channel/channel_client_server_service.h"

void runtime::ChannelClientServerService::OnChannelAcceptSocket(const runtime::socket::handle_type handle) noexcept
{
    OnChannelAccept(handle);
}

void runtime::ChannelClientServerService::getSubMsgTypeList(
    std::list<std::uint16_t>& msgTypeList) noexcept
{
    msgTypeList.push_back(runtime::AcceptProtocolRequestMessage::MSG_TYPE);
    runtime::ChannelClientService::getSubMsgTypeList(msgTypeList);
}

void runtime::ChannelClientServerService::processMessage(MessagePtr message) noexcept
{
    switch (message->getMsgType())
    {
        case runtime::AcceptProtocolRequestMessage::MSG_TYPE:
        {
            runtime::AcceptProtocolRequestMessage decodedMsg;
            if (runtime::decodeMessage(decodedMsg, message) == 0)
            {
                onMessage(decodedMsg, message->getSrcMsgAddr());
            }
            else
            {
                RUNTIME_CORE_RUN_WARNING_LOG(
                    "Failed to decode runtime message type: {}",
                    static_cast<std::uint16_t>(runtime::AcceptProtocolRequestMessage::MSG_TYPE));
            }
            break;
        }
        default:
        {
            runtime::ChannelClientService::processMessage(message);
            break;
        }
    }
}

void runtime::ChannelClientServerService::onMessage(AcceptProtocolRequestMessage& msg, [[maybe_unused]] const MessageAddress& rSrcMsgAddr) noexcept
{
    OnChannelAcceptSocket(msg.releaseSocket());
}
