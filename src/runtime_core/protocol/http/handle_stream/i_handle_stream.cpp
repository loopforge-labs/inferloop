// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/log.h"
#include "runtime_core/protocol/http/handle_stream/i_handle_stream.h"

runtime::IHandleStream::IHandleStream(const runtime::socket::handle_type handle) noexcept
    : m_handle(handle)
{
}

runtime::IHandleStream::~IHandleStream() noexcept
{
    if (RUNTIME_CORE_INVALID_HANDLE != m_handle)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Handle {} not properly closed in destructor", m_handle);
        runtime::socket::CloseSocket(m_handle);
        m_handle = RUNTIME_CORE_INVALID_HANDLE;
    }
}

void runtime::IHandleStream::Release() noexcept
{
    this->Close();
}

void runtime::IHandleStream::Close(runtime::socket::CloseMode mode) noexcept
{
    if (RUNTIME_CORE_INVALID_HANDLE != m_handle)
    {
        runtime::socket::CloseSocket(m_handle, mode);
        m_handle = RUNTIME_CORE_INVALID_HANDLE;
    }
}