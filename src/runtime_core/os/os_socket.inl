// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <netinet/tcp.h>

inline std::int32_t runtime::socket::setSockOpt(runtime::socket::handle_type handle, std::int32_t level, std::int32_t option_name, const void* optValue, socklen_t optlen) noexcept
{
    return ::setsockopt(handle, level, option_name, optValue, optlen);
}

// CloseSocket() intentionally lives in os_def.h and remains a thin wrapper.

inline std::int32_t runtime::socket::setSockOpt(const SocketView socket, const std::int32_t level, const std::int32_t option_name, const void* optValue, const socklen_t optlen) noexcept
{
    return setSockOpt(socket.getHandle(), level, option_name, optValue, optlen);
}

inline std::int32_t runtime::socket::HandleReadReady(const handle_type handle, const std::int32_t timeout) noexcept
{
    return HandleReady(handle, 1, 0, 0, timeout);
}

inline std::int32_t runtime::socket::HandleWriteReady(const handle_type handle, const std::int32_t timeout) noexcept
{
    return HandleReady(handle, 0, 1, 0, timeout);
}

inline std::int32_t runtime::socket::setNoDelay(const handle_type handle) noexcept
{
    constexpr std::int32_t nodelay = 1;

    return setSockOpt(handle, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof(std::int32_t));
}

inline std::int32_t runtime::socket::setNoDelay(const SocketView socket) noexcept
{
    return setNoDelay(socket.getHandle());
}

inline void runtime::socket::setTcpKeepAlive(const SocketView socket) noexcept
{
    setTcpKeepAlive(socket.getHandle());
}

inline bool runtime::socket::isSocketValid(const SocketView socket) noexcept
{
    return isSocketValid(socket.getHandle());
}

inline std::int32_t runtime::socket::getRemoteIpAddr(char* ipAddr, std::uint16_t& port, const SocketView socket) noexcept
{
    return getRemoteIpAddr(ipAddr, port, socket.getHandle());
}

inline std::int32_t runtime::socket::getLocalIpAddr(char* ipAddr, std::uint16_t& port, const SocketView socket) noexcept
{
    return getLocalIpAddr(ipAddr, port, socket.getHandle());
}

inline runtime::socket::s_size_t runtime::socket::SendMsg(const void* msg, const std::size_t msgSize, const SocketView socket) noexcept
{
    return SendMsg(msg, msgSize, socket.getHandle());
}

inline runtime::socket::s_size_t runtime::socket::Send_n(const void* buf, const std::size_t len, const SocketView socket) noexcept
{
    return Send_n(buf, len, socket.getHandle());
}
