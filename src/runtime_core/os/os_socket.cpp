// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/log.h"
#include <netinet/tcp.h>
#include <poll.h>
#include <unistd.h>

#include "runtime_core/os/os_last_error.h"
#include "runtime_core/os/os_socket.h"

namespace
{
    enum
    {
        kBacklogLen = 1024
    };

    enum class OPEN_PROT : std::uint32_t
    {
        kOpenTcp,
        kOpenUdp
    };

    runtime::socket::handle_type CreateSocket(OPEN_PROT prot) noexcept
    {
        runtime::socket::handle_type handle;

        handle = (prot == OPEN_PROT::kOpenTcp) ? ::socket(PF_INET, SOCK_STREAM, IPPROTO_TCP) : ::socket(PF_INET, SOCK_DGRAM, IPPROTO_UDP);

        if (RUNTIME_CORE_INVALID_HANDLE == handle)
        {
            RUNTIME_CORE_SYS_ERROR_LOG("Failed to open socket for protocol type: {}", static_cast<std::uint32_t>(prot));

            return RUNTIME_CORE_INVALID_HANDLE;
        }

        if (-1 == runtime::socket::setFlags(handle, RUNTIME_CORE_NONBLOCK))
        {
            RUNTIME_CORE_SYS_ERROR_LOG("Failed to set the socket to non-blocking mode");
            runtime::socket::CloseSocket(handle);

            return RUNTIME_CORE_INVALID_HANDLE;
        }

        // Close-on-exec to avoid fd leak across exec
        (void)::fcntl(handle, F_SETFD, FD_CLOEXEC);

        constexpr std::int32_t enableReuseAddr = 1;

        if (-1 == runtime::socket::setSockOpt(handle, SOL_SOCKET, SO_REUSEADDR, &enableReuseAddr, sizeof(enableReuseAddr)))
        {
            RUNTIME_CORE_SYS_ERROR_LOG("failed to reuse addr");
            runtime::socket::CloseSocket(handle);

            return RUNTIME_CORE_INVALID_HANDLE;
        }

        return handle;
    }

    runtime::socket::handle_type InitSocket(const char* ipAddr, const std::uint16_t portNo, const OPEN_PROT prot) noexcept
    {
        if (!ipAddr)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Invalid IP address (null pointer)");

            return RUNTIME_CORE_INVALID_HANDLE;
        }

        const runtime::socket::handle_type handle = CreateSocket(prot);

        if (RUNTIME_CORE_INVALID_HANDLE == handle)
        {
            return RUNTIME_CORE_INVALID_HANDLE;
        }

        {
            constexpr std::int32_t one = 1;
            (void)runtime::socket::setSockOpt(handle, SOL_SOCKET, SO_REUSEPORT, &one, sizeof(one));
        }

        sockaddr_in addr;

        if (!runtime::socket::parseIpv4Address(addr, ipAddr, portNo))
        {
            RUNTIME_CORE_SYS_ERROR_LOG("Failed to parse IP address: {}:{}", ipAddr, static_cast<std::int32_t>(portNo));
            runtime::socket::CloseSocket(handle);

            return RUNTIME_CORE_INVALID_HANDLE;
        }

        if (-1 == ::bind(handle, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)))
        {
            RUNTIME_CORE_SYS_ERROR_LOG("Failed to bind with addr: {}:{}", ipAddr, portNo);
            runtime::socket::CloseSocket(handle);

            return RUNTIME_CORE_INVALID_HANDLE;
        }

        return handle;
    }

    inline bool isBenignDisconnectError(int err) noexcept
    {
        return err == EPIPE || err == ECONNRESET || err == ECONNABORTED || err == ENOTCONN;
    }

} // namespace

bool runtime::socket::parseIpv4Address(sockaddr_in& addr, const char* ipAddr, const std::uint16_t portNo) noexcept
{
    // Initialize the address structure
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(portNo);

    if (ipAddr && ipAddr[0] != '\0')
    {
        // Convert string IP address to binary form
        int result = inet_pton(AF_INET, ipAddr, &addr.sin_addr);
        if (result <= 0)
        {
            if (result == 0)
                RUNTIME_CORE_RUN_ERROR_LOG("IP address format is not valid: {}", ipAddr);
            else
                RUNTIME_CORE_SYS_ERROR_LOG("inet_pton failed for IP: {}", ipAddr);

            return false;
        }
    }
    else
    {
        // Use any available interface if no IP is specified
        addr.sin_addr.s_addr = INADDR_ANY;
    }

    return true;
}
runtime::socket::handle_type runtime::socket::openTcpSocket() noexcept
{
    return CreateSocket(OPEN_PROT::kOpenTcp);
}

runtime::socket::handle_type runtime::socket::openUdpSocket() noexcept
{
    return CreateSocket(OPEN_PROT::kOpenUdp);
}

runtime::socket::handle_type runtime::socket::openTcpSocket(const char* ipAddr, const std::uint16_t portNo) noexcept
{
    return InitSocket(ipAddr, portNo, OPEN_PROT::kOpenTcp);
}

runtime::socket::handle_type runtime::socket::openUdpSocket(const char* ipAddr, const std::uint16_t portNo) noexcept
{
    return InitSocket(ipAddr, portNo, OPEN_PROT::kOpenUdp);
}

runtime::socket::handle_type runtime::socket::openTcpListener(const char* ipAddr, const std::uint16_t portNo) noexcept
{
    const runtime::socket::handle_type handle = openTcpSocket(ipAddr, portNo);

    if (RUNTIME_CORE_INVALID_HANDLE == handle)
    {
        return RUNTIME_CORE_INVALID_HANDLE;
    }

    if (-1 == ::listen(handle, kBacklogLen))
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Failed to listen on addr: {}:{}", ipAddr, portNo);
        runtime::socket::CloseSocket(handle);

        return RUNTIME_CORE_INVALID_HANDLE;
    }

    return handle;
}

runtime::socket::handle_type runtime::socket::openListener(runtime::RuntimeString& ipAddr, const std::uint16_t port, runtime::RuntimeString& type) noexcept
{
    ipAddr.Trim();
    type.Trim();
    type.MakeLower();

    if (type == "tcp")
    {
        if (ipAddr.isEmpty())
        {
            return openTcpListener(nullptr, port);
        }
        return openTcpListener(ipAddr.c_str(), port);
    }
    RUNTIME_CORE_RUN_WARNING_LOG("Invalid socket type: '{}'. Only 'tcp' is allowed.", type.c_str());

    return RUNTIME_CORE_INVALID_HANDLE;
}

runtime::socket::handle_type runtime::socket::Accept(runtime::socket::handle_type hMaster, sockaddr* cltAddr, socklen_t* addrLen) noexcept
{
    const runtime::socket::handle_type handle = accept4(hMaster, cltAddr, addrLen, SOCK_NONBLOCK | SOCK_CLOEXEC);

    if (RUNTIME_CORE_UNLIKELY(RUNTIME_CORE_INVALID_HANDLE == handle))
    {
        RUNTIME_CORE_RUN_WARNING_LOG("Accept returned an invalid socket handle.");
        return RUNTIME_CORE_INVALID_HANDLE;
    }

    return handle;
}

// ==================== Network Operations (originally from os_net.cpp) ====================

std::int32_t runtime::socket::HandleReady(runtime::socket::handle_type handle, std::int32_t read_ready, std::int32_t write_ready, [[maybe_unused]] std::int32_t exception_ready, const std::int32_t timeout) noexcept
{
    struct pollfd fds = {};

    fds.fd = handle;
    fds.events = static_cast<short>((read_ready ? POLLIN : 0) | (write_ready ? POLLOUT : 0));

    // Prevent integer overflow: timeout * 1000 may overflow
    const std::int32_t timeout_ms = (timeout > INT32_MAX / 1000)
        ? INT32_MAX
        : timeout * 1000;

    const std::int32_t result = ::poll(&fds, 1, timeout_ms);

    if (result == 0)
    {
        errno = ETIME;
    }

    return result;
}

void runtime::socket::setTcpKeepAlive(runtime::socket::handle_type handle) noexcept
{
    std::int32_t val = 1;

    if (runtime::socket::setSockOpt(handle, SOL_SOCKET, SO_KEEPALIVE, &val, sizeof(val)) != 0)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Failed to set SO_KEEPALIVE");
        return;
    }

    // TCP Keep-Alive parameters for faster dead connection detection
    // Total detection time: TCP_KEEPIDLE + (TCP_KEEPCNT * TCP_KEEPINTVL)
    // With these settings: 5 + (3 * 3) = 14 seconds maximum
    val = 3;  // Number of keep-alive probes
    if (runtime::socket::setSockOpt(handle, IPPROTO_TCP, TCP_KEEPCNT, &val, sizeof(val)) != 0)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Failed to set TCP_KEEPCNT");
    }

    val = 5;  // Start sending keep-alive probes after 5 seconds of idle time
    if (runtime::socket::setSockOpt(handle, IPPROTO_TCP, TCP_KEEPIDLE, &val, sizeof(val)) != 0)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Failed to set TCP_KEEPIDLE");
    }

    val = 3;  // Send keep-alive probes every 3 seconds
    if (runtime::socket::setSockOpt(handle, IPPROTO_TCP, TCP_KEEPINTVL, &val, sizeof(val)) != 0)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Failed to set TCP_KEEPINTVL");
    }
}

std::int32_t runtime::socket::setFlags(runtime::socket::handle_type handle, const std::int32_t flags) noexcept
{
    const std::int32_t tempFlags = ::fcntl(handle, F_GETFL, 0);
    if (tempFlags >= 0)
    {
        if ((tempFlags & flags) != flags)
        {
            if (::fcntl(handle, F_SETFL, tempFlags | flags) == -1)
            {
                return -1;
            }
        }

        return 0;
    }
    else
    {
        return -1;
    }
}

bool runtime::socket::isSocketValid(runtime::socket::handle_type handle) noexcept
{
    if (handle == RUNTIME_CORE_INVALID_HANDLE)
        return false;

    int saved_errno = errno;
    bool valid = (fcntl(handle, F_GETFL) != -1);
    errno = saved_errno;

    return valid;
}

runtime::socket::s_size_t runtime::socket::ReadMsg(char* msgBuf, const std::size_t msgBufLen, handle_type handle) noexcept
{
    // Input validation
    if (msgBuf == nullptr || msgBufLen == 0)
    {
        return NET_IO_ERROR;
    }

    // Prevent infinite loop: limit EINTR retries
    constexpr int MAX_EINTR_RETRIES = 5;
    int retry_count = 0;

    while (retry_count < MAX_EINTR_RETRIES)
    {
        const runtime::socket::s_size_t bytes = ::recv(handle, msgBuf, msgBufLen, MSG_DONTWAIT);

        if (bytes >= 0)
        {
            return bytes;
        }

        if (errno == EINTR)
        {
            ++retry_count;
            continue; // Signal interrupted, retry
        }

        if (errno == EAGAIN)
        {
            return NET_IO_WOULD_BLOCK; // Non-blocking call, no data available
        }

        RUNTIME_CORE_SYS_ERROR_LOG("Read error");
        return NET_IO_ERROR;
    }

    // Maximum retries exceeded
    RUNTIME_CORE_SYS_ERROR_LOG("Max EINTR retries exceeded in ReadMsg");
    return NET_IO_ERROR;
}

runtime::socket::s_size_t runtime::socket::SendMsg(const void* msg, const std::size_t msgSize, handle_type handle) noexcept
{
    // Input validation
    if (msg == nullptr && msgSize > 0)
    {
        return NET_IO_ERROR;
    }

    // Prevent infinite loop: limit EINTR retries
    constexpr int MAX_EINTR_RETRIES = 5;
    int retry_count = 0;

    while (retry_count < MAX_EINTR_RETRIES)
    {
        runtime::socket::s_size_t byte = ::send(handle, msg, msgSize, MSG_DONTWAIT | MSG_NOSIGNAL);
        if (byte >= 0)
        {
            return byte;
        }

        if (errno == EINTR)
        {
            ++retry_count;
            continue; // Signal interrupted, retry
        }

        if (errno == EAGAIN || errno == ENOBUFS)
        {
            return NET_IO_WOULD_BLOCK; // Non-blocking call or buffer full
        }
        if (isBenignDisconnectError(errno))
        {
            RUNTIME_CORE_RUN_DEBUG_LOG("Peer disconnected during send, errno={}", errno);
            return NET_IO_ERROR;
        }
        RUNTIME_CORE_SYS_ERROR_LOG("Send error");
        return NET_IO_ERROR;
    }

    // Maximum retries exceeded
    RUNTIME_CORE_SYS_ERROR_LOG("Max EINTR retries exceeded in SendMsg");
    return NET_IO_ERROR;
}

/**
 * @brief Validates if a string is a valid IP address (IPv4 or IPv6)
 * @param ipAddr String to validate as IP address
 * @return true if string is a valid IP address, false otherwise
 */
bool runtime::socket::isValidIPAddress(const char* ipAddr) noexcept
{
    // Check for null pointer
    if (ipAddr == nullptr)
    {
        return false;
    }

    // Check for empty string
    if (*ipAddr == '\0')
    {
        return false;
    }

    // Use stack buffer to avoid dynamic allocation (noexcept functions should not use std::string)
    char addr6_buf[INET6_ADDRSTRLEN];
    const char* addr6_ptr = ipAddr;

    // Find IPv6 scope-id (e.g. fe80::1%eth0)
    const char* scope_pos = std::strchr(ipAddr, '%');
    if (scope_pos != nullptr)
    {
        const std::size_t len = static_cast<std::size_t>(scope_pos - ipAddr);
        if (len < sizeof(addr6_buf))
        {
            std::memcpy(addr6_buf, ipAddr, len);
            addr6_buf[len] = '\0';
            addr6_ptr = addr6_buf;
        }
        else
        {
            return false; // Address too long
        }
    }

    struct in_addr ipv4_addr;
    struct in6_addr ipv6_addr;

    // Try to parse as IPv4
    int result4 = inet_pton(AF_INET, ipAddr, &ipv4_addr);

    // Try to parse as IPv6 (without scope-id)
    int result6 = inet_pton(AF_INET6, addr6_ptr, &ipv6_addr);

    // If either conversion succeeded, it's a valid IP
    return (result4 == 1 || result6 == 1);
}

void runtime::socket::CloseSocket(handle_type fd, CloseMode mode) noexcept
{
    if (mode == CloseMode::Immediate)
    {
        // Immediate close with RST
        linger lin{1, 0};
        setsockopt(fd, SOL_SOCKET, SO_LINGER, &lin, sizeof(lin));
        close(fd);
        return;
    }

    // Graceful close: shutdown write side
    shutdown(fd, SHUT_WR);

    fd_set rfds;
    FD_ZERO(&rfds);
    FD_SET(fd, &rfds);
    timeval tv{5, 0};

    if (select(fd + 1, &rfds, nullptr, nullptr, &tv) > 0)
    {
        char buf[1024];
        ssize_t n;
        while ((n = recv(fd, buf, sizeof(buf), MSG_DONTWAIT)) > 0)
        {
        }
        if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != ECONNRESET)
        {
            RUNTIME_CORE_SYS_ERROR_LOG("Recv error during graceful close: {}", errno);
        }
    }
    close(fd);
}

runtime::socket::s_size_t runtime::socket::Send_n(const void* buf, std::size_t len, handle_type handle) noexcept
{
    // Parameter validation
    if (buf == nullptr && len > 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Invalid buffer pointer for non-zero length");
        return NET_IO_ERROR;
    }

    if (handle == RUNTIME_CORE_INVALID_HANDLE)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Invalid socket handle");
        return NET_IO_ERROR;
    }

    runtime::socket::s_size_t bytes_transferred = 0;
    const runtime::socket::s_size_t bufLen = static_cast<runtime::socket::s_size_t>(len);
    constexpr int MAX_RETRIES = 10; // Maximum number of consecutive retries
    int retry_count = 0;

    while (bytes_transferred < bufLen)
    {
        const runtime::socket::s_size_t remaining = bufLen - bytes_transferred;
        if (remaining <= 0)
        {
            break; // Defensive programming, should not happen in theory
        }
        const runtime::socket::s_size_t n = ::send(handle, static_cast<const char*>(buf) + bytes_transferred, static_cast<size_t>(bufLen - bytes_transferred), MSG_NOSIGNAL);

        if (n > 0)
        {
            bytes_transferred += n;
            retry_count = 0; // Reset retry counter on successful send
        }
        else if (n == 0)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Connection closed unexpectedly");
            return NET_IO_ERROR;
        }
        else
        {
            if (errno != EAGAIN && errno != ENOBUFS)
            {
                if (isBenignDisconnectError(errno))
                {
                    RUNTIME_CORE_RUN_DEBUG_LOG("Peer disconnected in Send_n, errno={}", errno);
                    return NET_IO_ERROR;
                }
                RUNTIME_CORE_RUN_ERROR_LOG("Send error: {}", errno);
                return NET_IO_ERROR;
            }

            // Wait for socket to become writable with reasonable timeout
            const int timeout_ms = 100; // 100 milliseconds timeout
            if (HandleWriteReady(handle, timeout_ms) == NET_IO_ERROR)
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Socket write timeout");
                return NET_IO_ERROR;
            }

            // Add retry limit to prevent infinite loops
            if (++retry_count > MAX_RETRIES)
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Maximum retries exceeded, sent {}/{} bytes", bytes_transferred, bufLen);
                return bytes_transferred > 0 ? bytes_transferred : NET_IO_ERROR;
            }
        }
    }

    return bytes_transferred;
}

namespace
{
    std::int32_t getIpAddr(bool isLocal, char* ipAddr, std::uint16_t& port, runtime::socket::handle_type handle) noexcept
    {
        // Use sockaddr_storage to support multiple address families (IPv4, IPv6, Unix)
        // Note: Caller must provide buffer of at least INET6_ADDRSTRLEN bytes
        sockaddr_storage storage{};
        socklen_t len = static_cast<socklen_t>(sizeof(storage));

        const std::int32_t result = (isLocal ? getsockname : getpeername)(
            handle, 
            reinterpret_cast<struct sockaddr*>(&storage), 
            &len);

        if (RUNTIME_CORE_UNLIKELY(result != 0))
        {
            RUNTIME_CORE_SYS_ERROR_LOG("get peer addr failed");
            return runtime::socket::NET_IO_ERROR;
        }

        if (storage.ss_family == AF_INET)
        {
            // IPv4 address
            const auto* sa = reinterpret_cast<const sockaddr_in*>(&storage);
            inet_ntop(AF_INET, &(sa->sin_addr), ipAddr, INET_ADDRSTRLEN);
            port = ntohs(sa->sin_port);
        }
        else
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Unsupported address family: {}", storage.ss_family);
            return runtime::socket::NET_IO_ERROR;
        }

        return 0;
    }
} // namespace

std::int32_t runtime::socket::getRemoteIpAddr(char* ipAddr, std::uint16_t& port, const handle_type handle) noexcept
{
    return getIpAddr(false, ipAddr, port, handle);
}

std::int32_t runtime::socket::getLocalIpAddr(char* ipAddr, std::uint16_t& port, const handle_type handle) noexcept
{
    return getIpAddr(true, ipAddr, port, handle);
}
