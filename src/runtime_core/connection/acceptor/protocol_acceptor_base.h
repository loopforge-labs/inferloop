// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

/**
 * @file protocol_acceptor_base.h
 * @brief Common abstract base class for protocol acceptors
 */
#pragma once

#include "runtime_core/os/os_def.h"
#include "runtime_core/os/os_socket.h"
#include "runtime_core/container/runtime_string.h"

namespace runtime
{
    /**
     * @brief Abstract base class for protocol acceptors (runtime polymorphism)
     * @details Provides a common interface for TCP and Unix Domain Socket acceptors.
     */
    class ProtocolAcceptorBase
    {
    public:
        virtual ~ProtocolAcceptorBase() noexcept = default;

        /**
         * @brief Open and start listening
         * @param addr IP address or Unix socket path
         * @param port Port number (ignored for Unix sockets)
         * @return 0 on success, -1 on failure
         */
        [[nodiscard]] virtual std::int32_t Open(const RuntimeString& addr, std::uint16_t port) noexcept = 0;

        /**
         * @brief Close the acceptor
         */
        virtual void Close() noexcept = 0;

        /**
         * @brief Get the listening socket handle
         */
        [[nodiscard]] virtual runtime::socket::handle_type getHandle() const noexcept = 0;

        /**
         * @brief Get a borrowed view of the listening socket
         */
        [[nodiscard]] runtime::socket::SocketView getSocketView() const noexcept
        {
            return runtime::socket::SocketView(getHandle());
        }

        /**
         * @brief Register interest mask on the listening socket without reopening it
         */
        [[nodiscard]] virtual std::int32_t RegisterInterest(runtime::socket::react_mask_t mask) noexcept = 0;

        /**
         * @brief Unregister interest mask on the listening socket without closing it
         */
        [[nodiscard]] virtual std::int32_t UnregisterInterest(runtime::socket::react_mask_t mask) noexcept = 0;
    };
} // namespace runtime
