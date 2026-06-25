// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cassert>
#include "runtime_core/protocol/http/http_sio_handler.h"
#include "runtime_core/os/os_socket.h"

runtime::CHttpSioHandler::CHttpSioHandler(IHandleStream* const pHandleStream) noexcept
    : CHttpHandlerBase()
    , runtime::EpollReactor::EpollHandler(pHandleStream ? pHandleStream->GetSocketView() : runtime::socket::SocketView())
    , m_pHandleStream(pHandleStream)
    , m_bTcpKeepAlive(false)
{
    [[maybe_unused]] const auto initResult = this->Init();
}

runtime::CHttpSioHandler::~CHttpSioHandler() noexcept
{
    if (m_pHandleStream)
    {
        m_pHandleStream->Release();
    }
    this->setHandle(RUNTIME_CORE_INVALID_HANDLE);
}

runtime::socket::s_size_t runtime::CHttpSioHandler::DoActualSend(const char* const pData, const std::size_t nLen) noexcept
{
    assert(m_pHandleStream);
    return m_pHandleStream ? m_pHandleStream->SendMsg(const_cast<char*>(pData), nLen) : static_cast<runtime::socket::s_size_t>(-1);
}

std::int32_t runtime::CHttpSioHandler::ReadOnce() noexcept
{
    assert(m_pHandleStream);
    char* const pWrite = this->GetWritePtr();
    const std::size_t nCap = this->GetWritableSize();
    if (!pWrite || nCap == 0)
    {
        return 1; // would block until buffer enlarged by protocol
    }

    const runtime::socket::s_size_t nBits = m_pHandleStream->ReadMsg(pWrite, nCap);
    if (nBits > 0)
    {
        const std::int32_t procRes = this->ProcessReceivedData(static_cast<std::size_t>(nBits));
        // 0 means success, 1 means more data is needed, and -1 means error.
        return procRes;
    }
    if (nBits == runtime::socket::NET_IO_WOULD_BLOCK || nBits == -2)
    {
        return 1;
    }
    return -1;
}

void runtime::CHttpSioHandler::SetTcpKeepAlive() noexcept
{
    if (!m_bTcpKeepAlive)
    {
        runtime::socket::setTcpKeepAlive(m_pHandleStream->GetSocketView().getHandle());
        m_bTcpKeepAlive = true;
    }
}

void runtime::CHttpSioHandler::CloseSocket(const runtime::socket::CloseMode mode) noexcept
{
    if (m_pHandleStream)
    {
        m_pHandleStream->Close(mode);
    }
    this->setHandle(RUNTIME_CORE_INVALID_HANDLE);
}

void runtime::CHttpSioHandler::OnProcError() noexcept
{
    CloseSocket(runtime::socket::CloseMode::Immediate);
}

void runtime::CHttpSioHandler::HandleInput() noexcept
{
    switch (this->GetState())
    {
        case EN_HANDLER_STATE::INIT_STATE:
        case EN_HANDLER_STATE::PARSE_HTTP_HEAD_STATE:
        case EN_HANDLER_STATE::RECV_BODY_STATE:
        case EN_HANDLER_STATE::RECV_HALF_PACKAGE_BODY_STATE:
        case EN_HANDLER_STATE::RECV_CHUNKED_BODY_STATE:
        default:
        {
            const std::int32_t rc = ReadOnce();
            if (rc == -1)
            {
                OnReadError();
            }
            break;
        }
    }
}

void runtime::CHttpSioHandler::HandleOutput() noexcept
{
    char* const pCur = this->GetBuffer();
    const std::size_t nLeft = this->GetBufferLength();
    if (!pCur || nLeft == 0)
    {
        OnFinishSend();
        return;
    }

    const runtime::socket::s_size_t nByte = DoActualSend(pCur, nLeft);
    if (nByte == static_cast<runtime::socket::s_size_t>(nLeft))
    {
        this->Reset();
        OnFinishSend();
    }
    else if (nByte == runtime::socket::NET_IO_ERROR || nByte == 0)
    {
        OnSendError();
    }
    else if (nByte == runtime::socket::NET_IO_WOULD_BLOCK)
    {
        // keep waiting
    }
    else if (nByte > 0 && static_cast<std::size_t>(nByte) < nLeft)
    {
        // Partial send - update buffer pointer and remaining bytes
        // The reactor's write event remains registered and will trigger HandleOutput again
        m_pCurBuf += nByte;
        m_nBytes -= static_cast<std::size_t>(nByte);
    }
    else
    {
        OnSendError();
    }
}

std::int32_t runtime::CHttpSioHandler::RegisterHandler(runtime::ServiceReactor& service, const runtime::socket::react_mask_t nMask) noexcept
{
    return service.RegisterHandler(this, nMask);
}

std::int32_t runtime::CHttpSioHandler::UnregisterHandler(runtime::ServiceReactor& service, const runtime::socket::react_mask_t nMask) noexcept
{
    return service.UnregisterHandler(this, nMask);
}
