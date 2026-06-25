// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

/**
 * @file channel_connector_base.h
 * @brief Connector interface for channel protocol
 */
#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/connection/connector/protocol_connector_base.h"

namespace runtime
{
    /**
     * @brief Connector interface for channel protocol
     * @details Adds accessors for HandleID, RemoteAddr, and ProtType
     */
    class ProtocolChannelConnectorBase : public ProtocolConnectorBase
    {
    public:
        [[nodiscard]] virtual std::uint32_t getHandleID() const noexcept = 0;
        [[nodiscard]] virtual const IpAddress& getRemoteAddr() const noexcept = 0;
        [[nodiscard]] virtual PROT_TYPE getProtType() const noexcept = 0;
    };
} // namespace runtime

