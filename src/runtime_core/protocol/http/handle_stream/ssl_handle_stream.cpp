// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/protocol/http/handle_stream/ssl_handle_stream.h"

#include <algorithm>
#include <climits>

#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/ssl.h>

#include "runtime_core/log.h"
#include "runtime_core/os/os_socket.h"

void runtime::CSslHandleStream::SslDeleter::operator()(SSL* ssl) const noexcept
{
    if (ssl)
    {
        SSL_free(ssl);
    }
}

runtime::CSslHandleStream::CSslHandleStream(SSL* ssl, const runtime::socket::handle_type handle) noexcept
    : IHandleStream(handle)
    , m_ssl(ssl)
{
    BIO* rbioInt = nullptr;
    BIO* wbioInt = nullptr;
    if (BIO_new_bio_pair(&m_rbioExt, 0, &rbioInt, 0) != 1 ||
        BIO_new_bio_pair(&wbioInt, 0, &m_wbioExt, 0) != 1)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("BIO_new_bio_pair failed for HTTPS stream");
        BIO_free(rbioInt);
        BIO_free(wbioInt);
        BIO_free(m_rbioExt);
        BIO_free(m_wbioExt);
        m_rbioExt = nullptr;
        m_wbioExt = nullptr;
        return;
    }

    SSL_set_bio(m_ssl.get(), rbioInt, wbioInt);
    SSL_set_accept_state(m_ssl.get());
}

int runtime::CSslHandleStream::TryFlushWbio() noexcept
{
    while (m_wbioExt && BIO_ctrl_pending(m_wbioExt) > 0)
    {
        char* ptr = nullptr;
        const int avail = BIO_nread0(m_wbioExt, &ptr);
        if (avail <= 0)
        {
            break;
        }

        const runtime::socket::s_size_t sent =
            runtime::socket::SendMsg(ptr, static_cast<std::size_t>(avail), GetHandle());
        if (sent > 0)
        {
            BIO_nread(m_wbioExt, &ptr, static_cast<int>(sent));
            continue;
        }
        if (sent == runtime::socket::NET_IO_WOULD_BLOCK)
        {
            return 0;
        }
        return -1;
    }
    return 1;
}

runtime::socket::s_size_t runtime::CSslHandleStream::ReadMsg(char* pBuffer, const std::size_t nBufLen) noexcept
{
    if (!m_ssl || !m_rbioExt || !m_wbioExt || nBufLen == 0)
    {
        return 0;
    }

    if (BIO_ctrl_pending(m_wbioExt) > 0)
    {
        const int flushResult = TryFlushWbio();
        if (flushResult < 0)
        {
            return runtime::socket::NET_IO_ERROR;
        }
        if (BIO_ctrl_pending(m_wbioExt) > 0)
        {
            return runtime::socket::NET_IO_WOULD_BLOCK;
        }
    }

    char raw[16384];
    const runtime::socket::s_size_t rawN =
        runtime::socket::ReadMsg(raw, sizeof(raw), GetHandle());
    if (rawN == runtime::socket::NET_IO_WOULD_BLOCK)
    {
        return runtime::socket::NET_IO_WOULD_BLOCK;
    }
    if (rawN <= 0)
    {
        if (rawN == 0)
        {
            return 0;
        }
        return runtime::socket::NET_IO_ERROR;
    }

    if (BIO_write(m_rbioExt, raw, static_cast<int>(rawN)) <= 0)
    {
        return runtime::socket::NET_IO_ERROR;
    }

    const int wantLen = static_cast<int>(
        std::min<std::size_t>(nBufLen, static_cast<std::size_t>(INT_MAX)));
    const int n = SSL_read(m_ssl.get(), pBuffer, wantLen);

    static_cast<void>(TryFlushWbio());

    if (n > 0)
    {
        return n;
    }

    const int err = SSL_get_error(m_ssl.get(), n);
    if (err == SSL_ERROR_WANT_READ || err == SSL_ERROR_WANT_WRITE)
    {
        return runtime::socket::NET_IO_WOULD_BLOCK;
    }
    if (err == SSL_ERROR_ZERO_RETURN)
    {
        return 0;
    }

    RUNTIME_CORE_RUN_ERROR_LOG("SSL_read failed, error={}", err);
    return runtime::socket::NET_IO_ERROR;
}

runtime::socket::s_size_t runtime::CSslHandleStream::SendMsg(char* pBuffer, const std::size_t nBufLen) noexcept
{
    if (!m_ssl || !m_wbioExt || nBufLen == 0)
    {
        return 0;
    }

    if (BIO_ctrl_pending(m_wbioExt) > 0)
    {
        const int result = TryFlushWbio();
        if (result < 0)
        {
            return runtime::socket::NET_IO_ERROR;
        }
        if (BIO_ctrl_pending(m_wbioExt) > 0)
        {
            return runtime::socket::NET_IO_WOULD_BLOCK;
        }
        if (m_pendingPlainLen > 0)
        {
            const auto len = static_cast<runtime::socket::s_size_t>(m_pendingPlainLen);
            m_pendingPlainLen = 0;
            return len;
        }
    }

    const int wantLen = static_cast<int>(
        std::min<std::size_t>(nBufLen, static_cast<std::size_t>(INT_MAX)));
    const int n = SSL_write(m_ssl.get(), pBuffer, wantLen);
    if (n <= 0)
    {
        const int err = SSL_get_error(m_ssl.get(), n);
        if (err == SSL_ERROR_WANT_READ || err == SSL_ERROR_WANT_WRITE)
        {
            return runtime::socket::NET_IO_WOULD_BLOCK;
        }
        RUNTIME_CORE_RUN_ERROR_LOG("SSL_write failed, error={}", err);
        return runtime::socket::NET_IO_ERROR;
    }

    const int flushResult = TryFlushWbio();
    if (flushResult < 0)
    {
        return runtime::socket::NET_IO_ERROR;
    }
    if (BIO_ctrl_pending(m_wbioExt) > 0)
    {
        m_pendingPlainLen = static_cast<std::size_t>(n);
        return runtime::socket::NET_IO_WOULD_BLOCK;
    }

    return static_cast<runtime::socket::s_size_t>(n);
}

void runtime::CSslHandleStream::Release() noexcept
{
    if (m_ssl)
    {
        SSL_shutdown(m_ssl.get());
        m_ssl.reset();
    }
    BIO_free(m_rbioExt);
    m_rbioExt = nullptr;
    BIO_free(m_wbioExt);
    m_wbioExt = nullptr;

    IHandleStream::Release();
    delete this;
}
