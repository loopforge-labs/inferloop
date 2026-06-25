// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

/**
 * @file channel_tcp_connector.h
 * @brief channel TCP Connector using unified implementation
 */
#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/protocol/channel/channel_connector_impl.h"
#include "runtime_core/protocol/channel/channel_connector_base.h"

namespace runtime
{
    /**
     * @brief channel TCP Connector
     */
    template <typename SERVICE_TYPE>
    class ChannelTcpConnector : public ProtocolChannelConnectorImpl<SERVICE_TYPE, typename SERVICE_TYPE::TcpConnector, ProtocolChannelConnectorBase>
    {
        using Impl = ProtocolChannelConnectorImpl<SERVICE_TYPE, typename SERVICE_TYPE::TcpConnector, ProtocolChannelConnectorBase>;

    public:
        ChannelTcpConnector(SERVICE_TYPE& svc,
                         std::uint32_t handlerID,
                         const IpAddress& remoteAddr,
                         const IpAddress& localAddr,
                         PROT_TYPE protType) noexcept
            : Impl(svc, handlerID, remoteAddr, localAddr, protType)
        {
        }
    };
} // namespace runtime
