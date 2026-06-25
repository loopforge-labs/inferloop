// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cassert>
#include "runtime_core/protocol/http/http_types.h"

inline runtime::socket::s_size_t runtime::CTcpHandleStream::ReadMsg(char* pBuffer, const std::size_t nBufLen) noexcept
{
    const runtime::socket::handle_type h = GetHandle();
    assert(h != RUNTIME_CORE_INVALID_HANDLE);
    return runtime::http::ReadMsg(pBuffer, nBufLen, h);
}

inline runtime::socket::s_size_t runtime::CTcpHandleStream::SendMsg(char* pBuffer, const std::size_t nBufLen) noexcept
{
    const runtime::socket::handle_type h = GetHandle();
    assert(h != RUNTIME_CORE_INVALID_HANDLE);
    return runtime::http::SendMsg(pBuffer, nBufLen, h);
}