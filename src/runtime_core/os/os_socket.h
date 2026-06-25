// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>

#include "runtime_core/comm_def.h"

#include "runtime_core/export.h"

#include <sys/epoll.h>

#include "runtime_core/os/os_def.h"
#include "runtime_core/container/runtime_string.h"
#include "runtime_core/socket/socket_common.h"
#include "runtime_core/socket/socket_view.h"

#define RUNTIME_CORE_NONBLOCK O_NONBLOCK

namespace runtime::socket
{
    using socket_type = std::int32_t;
    using react_mask_t = std::uint32_t;

    // Negative values represent transport errors for non-blocking operations.
    enum NetIOResult : s_size_t
    {
        NET_IO_ERROR = -1,
        NET_IO_WOULD_BLOCK = -2
    };
    // Non-negative values are the number of bytes transferred.

    enum
    {
        kNullMask = 0,
        kReadMask = EPOLLIN,
        kWriteMask = EPOLLOUT,
        kAcceptMask = EPOLLIN,
        kConnectMask = EPOLLOUT,
        kErrorMask = EPOLLERR,
        kEdgeTriggerMask = EPOLLET,
        kAllEventsMask = kReadMask | kWriteMask | kErrorMask | kAcceptMask | kConnectMask
    };

    // Parses an IPv4 address string and port into a sockaddr_in structure.
    [[nodiscard]] RUNTIME_CORE_EXPORT bool parseIpv4Address(sockaddr_in& addr, const char* ipAddr, std::uint16_t portNo) noexcept;

    // Opens a non-blocking TCP socket.
    [[nodiscard]] RUNTIME_CORE_EXPORT runtime::socket::handle_type openTcpSocket() noexcept;

    // Opens a non-blocking UDP socket.
    [[nodiscard]] RUNTIME_CORE_EXPORT runtime::socket::handle_type openUdpSocket() noexcept;

    // Opens and binds a TCP socket.
    [[nodiscard]] RUNTIME_CORE_EXPORT runtime::socket::handle_type openTcpSocket(const char* ipAddr, std::uint16_t portNo) noexcept;

    // Opens and binds a UDP socket.
    [[nodiscard]] RUNTIME_CORE_EXPORT runtime::socket::handle_type openUdpSocket(const char* ipAddr, std::uint16_t portNo) noexcept;

    // Opens a TCP listener socket.
    [[nodiscard]] RUNTIME_CORE_EXPORT runtime::socket::handle_type openTcpListener(const char* ipAddr, std::uint16_t portNo) noexcept;

    // Opens a listener from string configuration. The retained tree only accepts TCP.
    [[nodiscard]] RUNTIME_CORE_EXPORT runtime::socket::handle_type openListener(runtime::RuntimeString& ipAddr, std::uint16_t port, runtime::RuntimeString& type) noexcept;

    // Accepts a client connection and returns a non-blocking socket.
    [[nodiscard]] RUNTIME_CORE_EXPORT runtime::socket::handle_type Accept(runtime::socket::handle_type hMaster, sockaddr* cltAddr, socklen_t* addrLen) noexcept;

    // Waits until a socket becomes ready or the timeout expires.
    [[nodiscard]] RUNTIME_CORE_EXPORT std::int32_t HandleReady(handle_type handle, std::int32_t read_ready, std::int32_t write_ready, std::int32_t exception_ready, std::int32_t timeout) noexcept;
    [[nodiscard]] std::int32_t HandleReadReady(handle_type handle, std::int32_t timeout) noexcept;
    [[nodiscard]] std::int32_t HandleWriteReady(handle_type handle, std::int32_t timeout) noexcept;

    // Sets descriptor flags such as O_NONBLOCK.
    [[nodiscard]] RUNTIME_CORE_EXPORT std::int32_t setFlags(handle_type handle, std::int32_t flags) noexcept;

    // Sets a socket option.
    [[nodiscard]] RUNTIME_CORE_EXPORT std::int32_t setSockOpt(handle_type handle, std::int32_t level, std::int32_t option_name, const void* optValue, socklen_t optlen) noexcept;
    [[nodiscard]] std::int32_t setSockOpt(SocketView socket, std::int32_t level, std::int32_t option_name, const void* optValue, socklen_t optlen) noexcept;

    // Enables TCP_NODELAY.
    [[nodiscard]] std::int32_t setNoDelay(handle_type handle) noexcept;
    [[nodiscard]] std::int32_t setNoDelay(SocketView socket) noexcept;

    // Enables TCP keepalive with the retained runtime defaults.
    void RUNTIME_CORE_EXPORT setTcpKeepAlive(handle_type handle) noexcept;
    void setTcpKeepAlive(SocketView socket) noexcept;

    // Returns whether the socket handle is valid.
    [[nodiscard]] RUNTIME_CORE_EXPORT bool isSocketValid(handle_type handle) noexcept;
    [[nodiscard]] bool isSocketValid(SocketView socket) noexcept;

    // Reads data into the provided buffer.
    [[nodiscard]] RUNTIME_CORE_EXPORT s_size_t ReadMsg(char* msgBuf, std::size_t msgBufLen, handle_type handle) noexcept;

    // Sends data on a socket.
    [[nodiscard]] RUNTIME_CORE_EXPORT s_size_t SendMsg(const void* msg, std::size_t msgSize, handle_type handle) noexcept;
    [[nodiscard]] s_size_t SendMsg(const void* msg, std::size_t msgSize, SocketView socket) noexcept;

    // Sends the full buffer unless an error occurs.
    [[nodiscard]] RUNTIME_CORE_EXPORT s_size_t Send_n(const void* buf, std::size_t len, handle_type handle) noexcept;
    [[nodiscard]] s_size_t Send_n(const void* buf, std::size_t len, SocketView socket) noexcept;

    // Returns the remote address as text and port.
    [[nodiscard]] RUNTIME_CORE_EXPORT std::int32_t getRemoteIpAddr(char* ipAddr, std::uint16_t& port, handle_type handle) noexcept;
    [[nodiscard]] std::int32_t getRemoteIpAddr(char* ipAddr, std::uint16_t& port, SocketView socket) noexcept;

    // Returns the local address as text and port.
    [[nodiscard]] RUNTIME_CORE_EXPORT std::int32_t getLocalIpAddr(char* ipAddr, std::uint16_t& port, handle_type handle) noexcept;
    [[nodiscard]] std::int32_t getLocalIpAddr(char* ipAddr, std::uint16_t& port, SocketView socket) noexcept;

    // Validates an IPv4 or IPv6 address string.
    [[nodiscard]] RUNTIME_CORE_EXPORT bool isValidIPAddress(const char* ipAddr) noexcept;

} // namespace runtime::socket

#include "runtime_core/os/os_socket.inl"
