// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/protocol/http/handle_stream/i_handle_stream.h"

namespace runtime
{
    class CTcpHandleStream final : public IHandleStream
    {
    public:
        explicit CTcpHandleStream(runtime::socket::handle_type handle) noexcept;
        ~CTcpHandleStream() noexcept override;

        runtime::socket::s_size_t ReadMsg(char* pBuffer, std::size_t nBufLen) noexcept override;
        runtime::socket::s_size_t SendMsg(char* pBuffer, std::size_t nBufLen) noexcept override;
        void Release() noexcept override;
    };
} // namespace runtime
#include "runtime_core/protocol/http/handle_stream/tcp_handle_stream.inl"