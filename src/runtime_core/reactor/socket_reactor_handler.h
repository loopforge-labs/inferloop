// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/reactor/reactor_handler.h"
#include "runtime_core/os/os_socket.h"

namespace runtime
{
    /**
     * @brief Mixin template adding socket I/O operations to reactor handlers
     *
     * This template class uses the Mixin pattern to add convenient socket
     * read/write operations to any reactor handler type. It provides a thin
     * wrapper around the low-level socket I/O functions.
     *
     * @tparam REACTOR_HANDLER Base handler type (e.g., ReactorHandler, SlotIndexReactorHandler)
     *
     * Design pattern: Mixin (Template-based composition)
     * - Adds socket I/O functionality without modifying base class
     * - Uses perfect forwarding to support any base constructor signature
     * - Provides const methods for thread-safe read/write operations
     *
     * Usage example:
     * @code
     * class MyHandler : public SocketReactorHandler<SlotIndexReactorHandler>
     * {
     *     void HandleInput() noexcept override {
     *         char buf[4096];
     *         auto n = ReadMsg(buf, sizeof(buf));
     *         if (n > 0) { // process data
     *         }
     *     }
     * };
     * @endcode
     */
    template <typename REACTOR_HANDLER>
    class SocketReactorHandler : public REACTOR_HANDLER
    {
    public:
        /**
         * @brief Constructs handler with perfect forwarding to base class
         *
         * Forwards all constructor arguments to the base REACTOR_HANDLER class,
         * enabling flexible initialization patterns.
         *
         * @tparam Args Variadic template parameter pack
         * @param args Arguments to forward to base class constructor
         */
        template <typename... Args>
        SocketReactorHandler(Args&&... args) noexcept;

        ~SocketReactorHandler() noexcept override;

    protected:
        /**
         * @brief Reads data from socket into buffer
         *
         * Non-blocking read operation. Returns immediately if no data available.
         *
         * @param msgBuf Buffer to receive data
         * @param msgBufLen Buffer size in bytes
         * @return Bytes read (>=0), NET_IO_ERROR (-1) on error, NET_IO_WOULD_BLOCK (-2) if no data
         * @note Thread-safe (const method)
         */
        runtime::socket::s_size_t ReadMsg(char* msgBuf, std::size_t msgBufLen) const noexcept;

        /**
         * @brief Sends data from buffer to socket
         *
         * Non-blocking write operation. May send partial data if buffer full.
         *
         * @param msgBuf Buffer containing data to send
         * @param msgBufLen Data size in bytes
         * @return Bytes sent (>=0), NET_IO_ERROR (-1) on error, NET_IO_WOULD_BLOCK (-2) if buffer full
         * @note Thread-safe (const method)
         * @note Caller must handle partial writes
         */
        runtime::socket::s_size_t SendMsg(const char* msgBuf, std::size_t msgBufLen) const noexcept;
    };
} // namespace runtime
#include "runtime_core/reactor/socket_reactor_handler.inl"
