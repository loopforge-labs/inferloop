// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <arpa/inet.h>
#include <chrono>
#include <cstring>
#include <set>
#include <thread>
#include <unistd.h>

#include <gtest/gtest.h>

#include "runtime_core/container/runtime_string.h"
#include "runtime_core/os/os_socket.h"
#include "runtime_core/socket/socket_view.h"

namespace
{
    std::uint16_t GetBoundPort(runtime::socket::handle_type handle)
    {
        sockaddr_in addr{};
        socklen_t len = sizeof(addr);
        if (::getsockname(handle, reinterpret_cast<sockaddr*>(&addr), &len) != 0)
        {
            return 0;
        }
        return ntohs(addr.sin_port);
    }
}

TEST(OsSocketTest, ParseIpv4AddressAcceptsValidAndWildcardInputs)
{
    sockaddr_in addr{};

    ASSERT_TRUE(runtime::socket::parseIpv4Address(addr, "127.0.0.1", 8080));
    EXPECT_EQ(addr.sin_family, AF_INET);
    EXPECT_EQ(ntohs(addr.sin_port), 8080);

    char text[INET_ADDRSTRLEN] = {};
    ASSERT_NE(::inet_ntop(AF_INET, &addr.sin_addr, text, sizeof(text)), nullptr);
    EXPECT_STREQ(text, "127.0.0.1");

    ASSERT_TRUE(runtime::socket::parseIpv4Address(addr, nullptr, 9000));
    EXPECT_EQ(addr.sin_addr.s_addr, INADDR_ANY);
    EXPECT_EQ(ntohs(addr.sin_port), 9000);

    ASSERT_TRUE(runtime::socket::parseIpv4Address(addr, "", 9001));
    EXPECT_EQ(addr.sin_addr.s_addr, INADDR_ANY);
    EXPECT_EQ(ntohs(addr.sin_port), 9001);
}

TEST(OsSocketTest, ParseAndValidateIpRejectInvalidAddressStrings)
{
    sockaddr_in addr{};
    EXPECT_FALSE(runtime::socket::parseIpv4Address(addr, "999.999.999.999", 80));
    EXPECT_FALSE(runtime::socket::parseIpv4Address(addr, "invalid", 80));

    EXPECT_TRUE(runtime::socket::isValidIPAddress("127.0.0.1"));
    EXPECT_TRUE(runtime::socket::isValidIPAddress("::1"));
    EXPECT_TRUE(runtime::socket::isValidIPAddress("fe80::1%lo"));
    EXPECT_FALSE(runtime::socket::isValidIPAddress(nullptr));
    EXPECT_FALSE(runtime::socket::isValidIPAddress(""));
    EXPECT_FALSE(runtime::socket::isValidIPAddress("300.1.1.1"));
}

TEST(OsSocketTest, OpenSocketHelpersReturnValidNonBlockingHandles)
{
    const auto tcp = runtime::socket::openTcpSocket();
    ASSERT_NE(tcp, RUNTIME_CORE_INVALID_HANDLE);
    EXPECT_TRUE(runtime::socket::isSocketValid(tcp));
    EXPECT_EQ(runtime::socket::setFlags(tcp, RUNTIME_CORE_NONBLOCK), 0);
    runtime::socket::CloseSocket(tcp);

    const auto udp = runtime::socket::openUdpSocket();
    ASSERT_NE(udp, RUNTIME_CORE_INVALID_HANDLE);
    EXPECT_TRUE(runtime::socket::isSocketValid(udp));
    runtime::socket::CloseSocket(udp);
}

TEST(OsSocketTest, BoundSocketAndListenerHelpersAssignUsablePorts)
{
    const auto tcp = runtime::socket::openTcpSocket("127.0.0.1", 0);
    ASSERT_NE(tcp, RUNTIME_CORE_INVALID_HANDLE);
    EXPECT_GT(GetBoundPort(tcp), 0);
    runtime::socket::CloseSocket(tcp);

    const auto udp = runtime::socket::openUdpSocket("127.0.0.1", 0);
    ASSERT_NE(udp, RUNTIME_CORE_INVALID_HANDLE);
    EXPECT_GT(GetBoundPort(udp), 0);
    runtime::socket::CloseSocket(udp);

    const auto listener = runtime::socket::openTcpListener("127.0.0.1", 0);
    ASSERT_NE(listener, RUNTIME_CORE_INVALID_HANDLE);
    EXPECT_GT(GetBoundPort(listener), 0);
    runtime::socket::CloseSocket(listener);
}

TEST(OsSocketTest, OpenListenerTrimsRuntimeStringArgumentsAndRejectsUnsupportedTypes)
{
    runtime::RuntimeString ip = " 127.0.0.1 ";
    runtime::RuntimeString type = " TCP ";

    const auto listener = runtime::socket::openListener(ip, 0, type);
    ASSERT_NE(listener, RUNTIME_CORE_INVALID_HANDLE);
    EXPECT_GT(GetBoundPort(listener), 0);
    EXPECT_STREQ(type.c_str(), "tcp");
    runtime::socket::CloseSocket(listener);

    runtime::RuntimeString badIp = "127.0.0.1";
    runtime::RuntimeString badType = "udp";
    EXPECT_EQ(runtime::socket::openListener(badIp, 0, badType), RUNTIME_CORE_INVALID_HANDLE);
}

TEST(OsSocketTest, SocketViewAndAddressQueriesReflectHandleState)
{
    const auto listener = runtime::socket::openTcpListener("127.0.0.1", 0);
    ASSERT_NE(listener, RUNTIME_CORE_INVALID_HANDLE);

    const runtime::socket::SocketView invalidView;
    EXPECT_FALSE(invalidView.isValid());
    EXPECT_FALSE(static_cast<bool>(invalidView));

    const runtime::socket::SocketView view(listener);
    EXPECT_TRUE(view.isValid());
    EXPECT_TRUE(static_cast<bool>(view));
    EXPECT_EQ(view.getHandle(), listener);
    EXPECT_EQ(view.nativeHandle(), listener);
    EXPECT_TRUE(runtime::socket::isSocketValid(view));

    char ipAddr[INET6_ADDRSTRLEN] = {};
    std::uint16_t port = 0;
    ASSERT_EQ(runtime::socket::getLocalIpAddr(ipAddr, port, listener), 0);
    EXPECT_STREQ(ipAddr, "127.0.0.1");
    EXPECT_EQ(port, GetBoundPort(listener));

    runtime::socket::CloseSocket(listener);
}

TEST(OsSocketTest, AcceptReturnsConnectedPeerAndRemoteAddress)
{
    const auto listener = runtime::socket::openTcpListener("127.0.0.1", 0);
    ASSERT_NE(listener, RUNTIME_CORE_INVALID_HANDLE);
    const std::uint16_t port = GetBoundPort(listener);
    ASSERT_GT(port, 0);

    std::thread client([port]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
        if (fd == -1)
        {
            return;
        }

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
        (void)::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        ::close(fd);
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    sockaddr_in remote{};
    socklen_t remoteLen = sizeof(remote);
    const auto accepted = runtime::socket::Accept(listener, reinterpret_cast<sockaddr*>(&remote), &remoteLen);
    ASSERT_NE(accepted, RUNTIME_CORE_INVALID_HANDLE);

    char remoteIp[INET_ADDRSTRLEN] = {};
    ASSERT_NE(::inet_ntop(AF_INET, &remote.sin_addr, remoteIp, sizeof(remoteIp)), nullptr);
    EXPECT_STREQ(remoteIp, "127.0.0.1");
    EXPECT_GT(ntohs(remote.sin_port), 0);

    char queriedRemoteIp[INET6_ADDRSTRLEN] = {};
    std::uint16_t queriedRemotePort = 0;
    ASSERT_EQ(runtime::socket::getRemoteIpAddr(queriedRemoteIp, queriedRemotePort, accepted), 0);
    EXPECT_STREQ(queriedRemoteIp, "127.0.0.1");
    EXPECT_GT(queriedRemotePort, 0);

    runtime::socket::CloseSocket(accepted);
    client.join();
    runtime::socket::CloseSocket(listener);
}
