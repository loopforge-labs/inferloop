// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

/**
 * @file channel_async_acceptor.inl
 * @brief Template implementation for ChannelAsyncAcceptor
 */

namespace runtime
{
    template <typename SERVICE_TYPE>
    ChannelAsyncAcceptor<SERVICE_TYPE>::ChannelAsyncAcceptor(SERVICE_TYPE& service) noexcept
        : m_service(service)
    {
    }

    template <typename SERVICE_TYPE>
    ChannelAsyncAcceptor<SERVICE_TYPE>::~ChannelAsyncAcceptor() noexcept
    {
        Close();
    }

    template <typename SERVICE_TYPE>
    std::int32_t ChannelAsyncAcceptor<SERVICE_TYPE>::Open(const RuntimeString& ipAddr,
                                                       std::uint16_t portNo,
                                                       const PROT_TYPE protType) noexcept
    {
        if (RUNTIME_CORE_UNLIKELY(protType != PROT_TYPE::kTcp))
        {
            return -1;
        }

        if (m_acceptor)
        {
            Close();
        }

        m_acceptor = new (std::nothrow) ChannelTcpAcceptor<SERVICE_TYPE>(m_service);

        if (RUNTIME_CORE_UNLIKELY(!m_acceptor))
        {
            return -1;
        }

        if (RUNTIME_CORE_UNLIKELY(m_acceptor->Open(ipAddr, portNo) != 0))
        {
            Close();
            return -1;
        }

        return 0;
    }

    template <typename SERVICE_TYPE>
    void ChannelAsyncAcceptor<SERVICE_TYPE>::Close() noexcept
    {
        if (m_acceptor)
        {
            // Concrete protocol acceptors already close their transport in their
            // destructors via ProtocolAcceptorImpl, so deleting is sufficient
            // and avoids double-closing the same handle.
            delete m_acceptor;
            m_acceptor = nullptr;
        }
    }

    template <typename SERVICE_TYPE>
    runtime::socket::handle_type ChannelAsyncAcceptor<SERVICE_TYPE>::getHandle() const noexcept
    {
        return m_acceptor ? m_acceptor->getHandle() : RUNTIME_CORE_INVALID_HANDLE;
    }

    template <typename SERVICE_TYPE>
    runtime::socket::SocketView ChannelAsyncAcceptor<SERVICE_TYPE>::getSocketView() const noexcept
    {
        return m_acceptor ? m_acceptor->getSocketView() : runtime::socket::SocketView();
    }

    template <typename SERVICE_TYPE>
    std::int32_t ChannelAsyncAcceptor<SERVICE_TYPE>::RegisterInterest(const runtime::socket::react_mask_t mask) noexcept
    {
        return m_acceptor ? m_acceptor->RegisterInterest(mask) : -1;
    }

    template <typename SERVICE_TYPE>
    std::int32_t ChannelAsyncAcceptor<SERVICE_TYPE>::UnregisterInterest(const runtime::socket::react_mask_t mask) noexcept
    {
        return m_acceptor ? m_acceptor->UnregisterInterest(mask) : -1;
    }
} // namespace runtime
