// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/os/os_socket.h"
#include "runtime_core/system_messages.h"

runtime::AcceptProtocolRequestMessage::~AcceptProtocolRequestMessage() noexcept
{
    if (m_handle != RUNTIME_CORE_INVALID_HANDLE)
    {
        runtime::socket::CloseSocket(m_handle);
    }
}

runtime::socket::handle_type runtime::AcceptProtocolRequestMessage::getHandle() const noexcept
{
    return m_handle;
}

bool runtime::AcceptProtocolRequestMessage::hasValidHandle() const noexcept
{
    return m_handle != RUNTIME_CORE_INVALID_HANDLE;
}

runtime::socket::handle_type runtime::AcceptProtocolRequestMessage::releaseHandle() noexcept
{
    const runtime::socket::handle_type handle = m_handle;
    m_handle = RUNTIME_CORE_INVALID_HANDLE;
    return handle;
}

runtime::socket::handle_type runtime::AcceptProtocolRequestMessage::releaseSocket() noexcept
{
    return releaseHandle();
}

void runtime::AcceptProtocolRequestMessage::adoptSocket(const runtime::socket::handle_type handle) noexcept
{
    if (m_handle != RUNTIME_CORE_INVALID_HANDLE)
    {
        runtime::socket::CloseSocket(m_handle);
    }
    m_handle = handle;
}
