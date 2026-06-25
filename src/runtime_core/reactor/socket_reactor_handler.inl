// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

/**
 * @brief Constructs handler with perfect forwarding to base class
 *
 * Uses perfect forwarding to pass all constructor arguments to the base
 * REACTOR_HANDLER class, preserving value categories (lvalue/rvalue).
 *
 * @tparam Args Variadic template parameter pack (deduced)
 * @param args Arguments to forward to base class constructor
 */
template <typename REACTOR_HANDLER>
template <typename... Args>
runtime::SocketReactorHandler<REACTOR_HANDLER>::SocketReactorHandler(Args&&... args) noexcept
    : REACTOR_HANDLER(std::forward<Args>(args)...)
{
}

/**
 * @brief Virtual destructor for proper polymorphic cleanup
 *
 * Defaulted destructor. Cleanup is handled by base class.
 */
template <typename REACTOR_HANDLER>
runtime::SocketReactorHandler<REACTOR_HANDLER>::~SocketReactorHandler() noexcept = default;

/**
 * @brief Reads data from socket into buffer
 *
 * Thin wrapper around runtime::socket::ReadMsg() that automatically uses this handler's
 * socket handle. Non-blocking operation suitable for use in reactor event loop.
 *
 * @param msgBuf Buffer to receive data (must be valid)
 * @param msgBufLen Buffer size in bytes
 * @return Number of bytes read (>=0), or:
 *         - NET_IO_ERROR (-1): Socket error (connection closed, system error)
 *         - NET_IO_WOULD_BLOCK (-2): No data available (EAGAIN/EWOULDBLOCK)
 * @note Thread-safe (const method, no state modification)
 * @note Caller must check return value and handle errors appropriately
 */
template <typename REACTOR_HANDLER>
inline runtime::socket::s_size_t runtime::SocketReactorHandler<REACTOR_HANDLER>::ReadMsg(char* msgBuf, const std::size_t msgBufLen) const noexcept
{
    return runtime::socket::ReadMsg(msgBuf, msgBufLen, this->nativeHandle());
}

/**
 * @brief Sends data from buffer to socket
 *
 * Thin wrapper around runtime::socket::SendMsg() that automatically uses this handler's
 * socket handle. Non-blocking operation suitable for use in reactor event loop.
 *
 * @param msgBuf Buffer containing data to send (must be valid)
 * @param msgBufLen Data size in bytes
 * @return Number of bytes sent (>=0), or:
 *         - NET_IO_ERROR (-1): Socket error (connection closed, system error)
 *         - NET_IO_WOULD_BLOCK (-2): Send buffer full (EAGAIN/EWOULDBLOCK)
 * @note Thread-safe (const method, no state modification)
 * @note May send partial data - caller must handle short writes
 * @note For guaranteed complete send, use runtime::socket::SendAllMsg() instead
 */
template <typename REACTOR_HANDLER>
inline runtime::socket::s_size_t runtime::SocketReactorHandler<REACTOR_HANDLER>::SendMsg(const char* msgBuf, const std::size_t msgBufLen) const noexcept
{
    return runtime::socket::SendMsg(msgBuf, msgBufLen, this->nativeHandle());
}
