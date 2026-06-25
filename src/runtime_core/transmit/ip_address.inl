// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

inline bool runtime::IpAddress::operator==(const IpAddress& addr) const noexcept
{
    return (m_port == addr.m_port) && (m_ipAddr == addr.m_ipAddr);
}

inline bool runtime::IpAddress::operator!=(const IpAddress& addr) const noexcept
{
    return (m_port != addr.m_port) || (m_ipAddr != addr.m_ipAddr);
}

inline void runtime::IpAddress::Clear() noexcept
{
    m_ipAddr.Clear();
    m_port = 0;
}

inline void runtime::IpAddress::setIpAddr(const char* ipAddr) noexcept
{
    m_ipAddr = ipAddr;
}

inline void runtime::IpAddress::setIpAddr(const RuntimeString& ipAddr) noexcept
{
    m_ipAddr = ipAddr;
}

inline runtime::RuntimeString& runtime::IpAddress::getIpAddr() noexcept
{
    return m_ipAddr;
}

inline const runtime::RuntimeString& runtime::IpAddress::getIpAddr() const noexcept
{
    return m_ipAddr;
}

inline void runtime::IpAddress::setPort(const std::uint16_t port) noexcept
{
    m_port = port;
}

inline std::uint16_t runtime::IpAddress::getPort() const noexcept
{
    return m_port;
}

inline bool runtime::IpAddress::operator<(const IpAddress& addr) const noexcept
{
    return std::tie(m_ipAddr, m_port) < std::tie(addr.m_ipAddr, addr.m_port);
}
