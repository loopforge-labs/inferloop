// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/socket/socket_view.h"

namespace runtime::socket
{
    SocketView::SocketView() noexcept = default;

    SocketView::SocketView(handle_type handle) noexcept
        : m_handle(handle)
    {
    }

    runtime::socket::handle_type SocketView::getHandle() const noexcept
    {
        return m_handle;
    }

    runtime::socket::handle_type SocketView::nativeHandle() const noexcept
    {
        return m_handle;
    }

    bool SocketView::isValid() const noexcept
    {
        return m_handle != RUNTIME_CORE_INVALID_HANDLE;
    }

    SocketView::operator bool() const noexcept
    {
        return isValid();
    }
}
