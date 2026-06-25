// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/protocol/http/handle_stream/tcp_handle_stream.h"

runtime::CTcpHandleStream::CTcpHandleStream(const runtime::socket::handle_type handle) noexcept
    : IHandleStream(handle)
{
}

runtime::CTcpHandleStream::~CTcpHandleStream() = default;

void runtime::CTcpHandleStream::Release() noexcept
{
    IHandleStream::Release();
    delete this;
}
