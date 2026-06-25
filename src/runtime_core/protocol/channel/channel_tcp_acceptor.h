// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

/**
 * @file channel_tcp_acceptor.h
 * @brief channel TCP Acceptor using unified implementation
 */
#pragma once

#include "runtime_core/connection/acceptor/protocol_acceptor_impl.h"
#include "runtime_core/connection/acceptor/protocol_acceptor_base.h"

namespace runtime
{
    /**
     * @brief channel TCP Acceptor
     */
    template <typename SERVICE_TYPE>
    class ChannelTcpAcceptor : public ProtocolAcceptorImpl<SERVICE_TYPE, typename SERVICE_TYPE::TcpAcceptor, ProtocolAcceptorBase>
    {
        using Impl = ProtocolAcceptorImpl<SERVICE_TYPE, typename SERVICE_TYPE::TcpAcceptor, ProtocolAcceptorBase>;

    public:
        explicit ChannelTcpAcceptor(SERVICE_TYPE& svc) noexcept
            : Impl(svc)
        {
        }
    };
} // namespace runtime
