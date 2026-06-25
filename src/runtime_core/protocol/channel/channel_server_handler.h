// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/protocol/channel/channel_handler.h"

namespace runtime
{
    template <typename SERVICE_TYPE, typename REACTOR_HANDLER>
    class ChannelServerHandler : public ChannelHandler<SERVICE_TYPE, REACTOR_HANDLER>
    {
    public:
        static constexpr std::size_t k_DEFAULT_MSG_BUF_SIZE = 4 * 1024 * 1024;

        template <typename... Args>
        ChannelServerHandler(Args&&... args) noexcept;
    };
} // namespace runtime
#include "runtime_core/protocol/channel/channel_server_handler.inl"