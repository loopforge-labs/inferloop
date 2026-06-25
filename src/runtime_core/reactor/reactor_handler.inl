// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/project_assert.h"

inline runtime::socket::react_mask_t runtime::ReactorHandler::getServiceMask() const noexcept
{
    return m_mask;
}

inline void runtime::ReactorHandler::resetServiceMask() noexcept
{
    m_mask = runtime::socket::kNullMask;
}

inline runtime::socket::react_mask_t runtime::ReactorHandler::setServiceMask(const runtime::socket::react_mask_t mask) noexcept
{
    m_mask |= mask;

    return m_mask;
}

inline runtime::socket::react_mask_t runtime::ReactorHandler::clearServiceMask(const runtime::socket::react_mask_t mask) noexcept
{
    m_mask &= ~mask;

    return m_mask;
}

inline runtime::socket::handle_type runtime::ReactorHandler::getHandle() const noexcept
{
    return m_handle;
}

inline runtime::socket::handle_type runtime::ReactorHandler::nativeHandle() const noexcept
{
    return m_handle;
}

inline runtime::socket::SocketView runtime::ReactorHandler::getSocketView() const noexcept
{
    return runtime::socket::SocketView(m_handle);
}

inline runtime::socket::handle_type runtime::ReactorHandler::releaseSocket() noexcept
{
    const runtime::socket::handle_type handle = m_handle;
    m_handle = RUNTIME_CORE_INVALID_HANDLE;
    return handle;
}

inline void runtime::ReactorHandler::adoptSocket(const runtime::socket::handle_type handle,
                                                 const runtime::socket::CloseMode mode) noexcept
{
    RUNTIME_CORE_ASSERT(m_handle == RUNTIME_CORE_INVALID_HANDLE);
    m_handle = handle;
    m_closeMode = mode;
}

inline void runtime::ReactorHandler::resetSocket(const runtime::socket::handle_type handle, const runtime::socket::CloseMode mode) noexcept
{
    closeHandle(mode);
    if (handle != RUNTIME_CORE_INVALID_HANDLE)
    {
        m_handle = handle;
        m_closeMode = mode;
    }
}

inline void runtime::ReactorHandler::setCloseMode(const runtime::socket::CloseMode mode) noexcept
{
    m_closeMode = mode;
}

inline runtime::socket::CloseMode runtime::ReactorHandler::getCloseMode() const noexcept
{
    return m_closeMode;
}

inline void runtime::ReactorHandler::setHandle(const runtime::socket::handle_type handle) noexcept
{
    m_handle = handle;
}

inline void runtime::ReactorHandler::setHandle(const runtime::socket::SocketView socket) noexcept
{
    setHandle(socket.getHandle());
}
