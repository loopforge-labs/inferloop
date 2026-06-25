// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

/**
 * @file protocol_connector_base.h
 * @brief Common abstract base class for protocol connectors
 */
#pragma once

#include "runtime_core/app_manager.h"
#include "runtime_core/transmit/ip_address.h"

namespace runtime
{
    /**
     * @brief Abstract base class for protocol connectors
     * @details Provides a common interface for TCP and Unix Domain Socket connectors
     */
    class ProtocolConnectorBase
    {
    public:
        virtual ~ProtocolConnectorBase() noexcept = default;

        /**
         * @brief Start async connection
         * @param timeoutMs Connection timeout in milliseconds
         * @return 0 on success (connection in progress), -1 on failure
         */
        virtual std::int32_t StartConnect(std::uint32_t timeoutMs = 5000) noexcept = 0;

        /**
         * @brief Close the connection
         */
        virtual void Close() noexcept = 0;

        // Accessors
        [[nodiscard]] virtual const IpAddress& getLocalAddr() const noexcept = 0;
    };
} // namespace runtime
