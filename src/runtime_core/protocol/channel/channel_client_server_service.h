// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <list>

#include "runtime_core/export.h"

#include "runtime_core/protocol/channel/channel_client_service.h"
#include "runtime_core/system_messages.h"

namespace runtime
{
    class RUNTIME_CORE_EXPORT ChannelClientServerService : public ChannelClientService
    {
    public:
        virtual void OnChannelAccept(runtime::socket::handle_type handle) noexcept = 0;
        virtual void OnChannelAcceptSocket(runtime::socket::handle_type handle) noexcept;

        void getSubMsgTypeList(std::list<std::uint16_t>& msgTypeList) noexcept override;
        void processMessage(MessagePtr message) noexcept;

        void onMessage(AcceptProtocolRequestMessage& msg, const MessageAddress& rSrcMsgAddr) noexcept;
    };
} // namespace runtime
