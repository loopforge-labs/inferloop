// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/export.h"
#include "runtime_core/container/runtime_string.h"

namespace runtime
{
    class RUNTIME_CORE_EXPORT IpAddress
    {
    public:
        IpAddress() noexcept;
        IpAddress(const char* ipAddr, std::uint16_t port) noexcept;
        IpAddress(const RuntimeString& ipAddr, std::uint16_t port) noexcept;
        explicit IpAddress(const RuntimeString& ipAddr) noexcept;
        explicit IpAddress(const char* ipAddr) noexcept;

        IpAddress(const IpAddress& other) noexcept = default;
        IpAddress(IpAddress&& other) noexcept = default;
        IpAddress& operator=(const IpAddress& other) noexcept = default;
        IpAddress& operator=(IpAddress&& other) noexcept = default;
        ~IpAddress() noexcept = default;

        bool operator<(const IpAddress& addr) const noexcept;
        bool operator==(const IpAddress& addr) const noexcept;
        bool operator!=(const IpAddress& addr) const noexcept;

        void Clear() noexcept;
        void setIpAddr(const char* ipAddr) noexcept;
        void setIpAddr(const RuntimeString& ipAddr) noexcept;
        [[nodiscard]] RuntimeString& getIpAddr() noexcept;
        [[nodiscard]] const RuntimeString& getIpAddr() const noexcept;
        void setPort(std::uint16_t port) noexcept;
        [[nodiscard]] std::uint16_t getPort() const noexcept;

    private:
        RuntimeString m_ipAddr;
        std::uint16_t m_port;
    };
} // namespace runtime
#include "runtime_core/transmit/ip_address.inl"
