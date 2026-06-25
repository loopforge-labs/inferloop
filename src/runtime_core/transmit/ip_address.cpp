// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/transmit/ip_address.h"

runtime::IpAddress::IpAddress(const RuntimeString& ipAddr, const std::uint16_t port) noexcept
    : m_ipAddr(ipAddr)
    , m_port(port)
{
}

runtime::IpAddress::IpAddress() noexcept
    : IpAddress(RuntimeString(), 0)
{
}

runtime::IpAddress::IpAddress(const char* ipAddr, const std::uint16_t port) noexcept
    : IpAddress(RuntimeString(ipAddr), port)
{
}

runtime::IpAddress::IpAddress(const RuntimeString& ipAddr) noexcept
    : IpAddress(ipAddr, 0)
{
}

runtime::IpAddress::IpAddress(const char* ipAddr) noexcept
    : IpAddress(RuntimeString(ipAddr), 0)
{
}
