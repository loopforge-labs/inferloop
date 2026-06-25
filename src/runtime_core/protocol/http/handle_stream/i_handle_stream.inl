// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/os/os_socket.h"

inline runtime::socket::handle_type runtime::IHandleStream::GetHandle() const noexcept
{
    return m_handle;
}

inline runtime::socket::SocketView runtime::IHandleStream::GetSocketView() const noexcept
{
    return runtime::socket::SocketView(m_handle);
}

inline void runtime::IHandleStream::SetHandle(const runtime::socket::handle_type handle) noexcept
{
    m_handle = handle;
}