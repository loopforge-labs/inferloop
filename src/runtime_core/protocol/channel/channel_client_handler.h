// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/protocol/channel/channel_handler.h"
#include "runtime_core/app_manager.h"
#include "runtime_core/transmit/ip_address.h"

namespace runtime
{
    template <typename SERVICE_TYPE, typename REACTOR_HANDLER>
    class ChannelClientHandler : public ChannelHandler<SERVICE_TYPE, REACTOR_HANDLER>
    {
    public:
        static constexpr std::size_t k_DEFAULT_MSG_BUF_SIZE = 4 * 1024 * 1024;

        template <typename... Args>
        ChannelClientHandler(const IpAddress& rRemoteAddr, const IpAddress& localAddr, const PROT_TYPE protType, Args&&... args) noexcept;

        [[nodiscard]] inline const IpAddress& getRemoteAddr() const noexcept;
        [[nodiscard]] inline const IpAddress& getLocalAddr() const noexcept;
        [[nodiscard]] inline PROT_TYPE getProtType() const noexcept;

    private:
        const IpAddress m_remoteAddr;
        const IpAddress m_localAddr;
        const PROT_TYPE m_protType;
    };
} // namespace runtime
#include "runtime_core/protocol/channel/channel_client_handler.inl"