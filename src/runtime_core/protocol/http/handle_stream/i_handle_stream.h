// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/os/os_def.h"
#include "runtime_core/os/os_socket.h"

namespace runtime
{
    class IHandleStream
    {
    public:
        explicit IHandleStream(runtime::socket::handle_type handle) noexcept;
        virtual ~IHandleStream() noexcept;

        virtual runtime::socket::s_size_t ReadMsg(char* pBuffer, std::size_t nBufLen) noexcept = 0;
        virtual runtime::socket::s_size_t SendMsg(char* pBuffer, std::size_t nBufLen) noexcept = 0;
        virtual void Release() noexcept;

        runtime::socket::handle_type GetHandle() const noexcept;
        runtime::socket::SocketView GetSocketView() const noexcept;
        void Close(runtime::socket::CloseMode mode = runtime::socket::CloseMode::Immediate) noexcept;

    protected:
        void SetHandle(runtime::socket::handle_type handle) noexcept;

    private:
        runtime::socket::handle_type m_handle;
    };
} // namespace runtime
#include "runtime_core/protocol/http/handle_stream/i_handle_stream.inl"