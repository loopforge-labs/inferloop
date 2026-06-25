// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstddef>
#include <memory>

#include "runtime_core/protocol/http/handle_stream/i_handle_stream.h"

typedef struct ssl_st SSL;
typedef struct bio_st BIO;

namespace runtime
{
    /**
     * SSL/TLS stream for accepted HTTPS sockets.
     *
     * Uses OpenSSL BIO pairs so TLS handshakes and encrypted writes can be
     * driven by the existing non-blocking HTTP handler without special cases.
     */
    class CSslHandleStream final : public IHandleStream
    {
    public:
        CSslHandleStream(SSL* ssl, runtime::socket::handle_type handle) noexcept;
        ~CSslHandleStream() noexcept override = default;

        runtime::socket::s_size_t ReadMsg(char* pBuffer, std::size_t nBufLen) noexcept override;
        runtime::socket::s_size_t SendMsg(char* pBuffer, std::size_t nBufLen) noexcept override;
        void Release() noexcept override;

    private:
        int TryFlushWbio() noexcept;

        struct SslDeleter
        {
            void operator()(SSL* ssl) const noexcept;
        };

        std::unique_ptr<SSL, SslDeleter> m_ssl;
        BIO* m_rbioExt{nullptr};
        BIO* m_wbioExt{nullptr};
        std::size_t m_pendingPlainLen{0};
    };
} // namespace runtime
