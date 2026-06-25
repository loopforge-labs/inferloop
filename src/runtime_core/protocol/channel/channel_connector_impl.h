// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

/**
 * @file channel_connector_impl.h
 * @brief channel Protocol Connector Implementation
 */
#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/connection/connector/protocol_connector_impl.h"
#include "runtime_core/protocol/channel/channel_connector_base.h"

namespace runtime
{
    /**
     * @brief channel Protocol Connector Implementation
     * @details Adds support for Handle ID, Protocol Type, and Remote Address accessors
     */
    template <typename SERVICE_TYPE, typename TRANSPORT_BASE, typename CONNECTOR_BASE_INTERFACE>
    class ProtocolChannelConnectorImpl : public ProtocolConnectorImpl<SERVICE_TYPE, TRANSPORT_BASE, CONNECTOR_BASE_INTERFACE>
    {
        using BaseImpl = ProtocolConnectorImpl<SERVICE_TYPE, TRANSPORT_BASE, CONNECTOR_BASE_INTERFACE>;

    public:
        ProtocolChannelConnectorImpl(SERVICE_TYPE& svc,
                                  std::uint32_t handlerID,
                                  const IpAddress& remoteAddr,
                                  const IpAddress& localAddr,
                                  PROT_TYPE protType) noexcept
            : BaseImpl(svc, remoteAddr, localAddr)
            , m_handlerID(handlerID)
            , m_protType(protType)
        {
        }

        // === ProtocolChannelConnectorBase Implementation ===

        [[nodiscard]] std::uint32_t getHandleID() const noexcept override
        {
            return m_handlerID;
        }

        [[nodiscard]] const IpAddress& getRemoteAddr() const noexcept override
        {
            return this->getRemoteAddrInternal();
        }

        [[nodiscard]] PROT_TYPE getProtType() const noexcept override
        {
            return m_protType;
        }

    private:
        std::uint32_t m_handlerID;
        PROT_TYPE m_protType;
    };
} // namespace runtime
