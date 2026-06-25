// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/protocol/http/https_synch_acceptor.h"

#include <cassert>
#include <cstring>

#include <openssl/conf.h>
#include <openssl/err.h>
#include <openssl/ssl.h>

#include "runtime_core/app_manager.h"
#include "runtime_core/encrypt_lib.h"
#include "runtime_core/log.h"
#include "runtime_core/protocol/http/http_service_factory.h"

namespace
{
    class CHttpsAcceptorFactory final : public runtime::IServiceFactory
    {
    public:
        explicit CHttpsAcceptorFactory(runtime::ServiceReactor* svc) noexcept
            : m_svc(svc)
        {
        }

        runtime::ServiceReactor* CreateSvc() noexcept override { return m_svc; }

    private:
        runtime::ServiceReactor* m_svc;
    };

    void LogSslError(const char* operation) noexcept
    {
        unsigned long error = ERR_get_error();
        char errorString[256];
        ERR_error_string_n(error, errorString, sizeof(errorString));
        RUNTIME_CORE_RUN_WARNING_LOG("SSL error during {}: {} ({})",
                                     operation, errorString, error);
    }
} // namespace

void runtime::CHttpsSyncAcceptor::SslCtxDeleter::operator()(SSL_CTX* ctx) const noexcept
{
    if (ctx)
    {
        SSL_CTX_free(ctx);
    }
}

std::int32_t runtime::CHttpsSyncAcceptor::Open(const RuntimeString& strIpAddr,
                                               const std::uint16_t nPortNo) noexcept
{
    m_strIpAddr = strIpAddr;
    m_nPortNo = nPortNo;

    CHttpsAcceptorFactory factory(static_cast<runtime::ServiceReactor*>(this));
    if (runtime::RegisterAcceptorService(&factory))
    {
        return -1;
    }
    return 0;
}

void runtime::CHttpsSyncAcceptor::SetCertificateFiles(RuntimeString certFile,
                                                      RuntimeString keyFile,
                                                      RuntimeString caFile) noexcept
{
    m_certFile = std::move(certFile);
    m_keyFile = std::move(keyFile);
    m_caFile = std::move(caFile);
}

void runtime::CHttpsSyncAcceptor::FillDefaultCertificateFiles() noexcept
{
    if (!m_certFile.isEmpty() && !m_keyFile.isEmpty() && !m_caFile.isEmpty())
    {
        return;
    }

    std::string root;
    if (const auto* app = runtime::AppManager::Instance(); app)
    {
        root = app->getWorkRoot();
    }
    if (root.empty())
    {
        root = ".";
    }
    if (!root.empty() && root.back() == '/')
    {
        root.pop_back();
    }

    if (m_certFile.isEmpty())
    {
        const std::string path = root + "/ca/server/server-cert.pem";
        m_certFile.Assign(path.data(), path.size());
    }
    if (m_keyFile.isEmpty())
    {
        const std::string path = root + "/ca/server/server-key.pem";
        m_keyFile.Assign(path.data(), path.size());
    }
    if (m_caFile.isEmpty())
    {
        const std::string path = root + "/ca/server/ca-cert.pem";
        m_caFile.Assign(path.data(), path.size());
    }
}

std::int32_t runtime::CHttpsSyncAcceptor::InitSslContext() noexcept
{
    if (!runtime::InitOpenSsl())
    {
        return -1;
    }

    FillDefaultCertificateFiles();

    std::unique_ptr<SSL_CTX, SslCtxDeleter> ctx(SSL_CTX_new(TLS_server_method()));
    if (!ctx)
    {
        LogSslError("creating SSL context");
        return -1;
    }

    SSL_CTX_set_min_proto_version(ctx.get(), TLS1_2_VERSION);
    SSL_CTX_set_max_proto_version(ctx.get(), TLS1_3_VERSION);

    static constexpr const char* TLS12_CIPHERS =
        "ECDHE-ECDSA-AES128-GCM-SHA256:"
        "ECDHE-RSA-AES128-GCM-SHA256:"
        "ECDHE-ECDSA-AES256-GCM-SHA384:"
        "ECDHE-RSA-AES256-GCM-SHA384:"
        "ECDHE-ECDSA-CHACHA20-POLY1305:"
        "ECDHE-RSA-CHACHA20-POLY1305:"
        "DHE-RSA-AES128-GCM-SHA256:"
        "DHE-RSA-AES256-GCM-SHA384";

    if (SSL_CTX_set_cipher_list(ctx.get(), TLS12_CIPHERS) != 1)
    {
        LogSslError("setting TLS 1.2 ciphers");
        return -1;
    }

    static constexpr const char* TLS13_CIPHERS =
        "TLS_AES_128_GCM_SHA256:TLS_AES_256_GCM_SHA384:TLS_CHACHA20_POLY1305_SHA256";
    if (SSL_CTX_set_ciphersuites(ctx.get(), TLS13_CIPHERS) != 1)
    {
        LogSslError("setting TLS 1.3 ciphers");
        return -1;
    }

    SSL_CTX_set_options(ctx.get(), SSL_OP_SINGLE_DH_USE | SSL_OP_NO_COMPRESSION);
    SSL_CTX_set_mode(ctx.get(), SSL_MODE_RELEASE_BUFFERS);
    SSL_CTX_set_read_ahead(ctx.get(), 1);
    SSL_CTX_set_session_id_context(ctx.get(),
                                   reinterpret_cast<const unsigned char*>("HTTP"),
                                   static_cast<unsigned int>(std::strlen("HTTP")));
    SSL_CTX_set_session_cache_mode(ctx.get(),
                                   SSL_SESS_CACHE_SERVER |
                                       SSL_SESS_CACHE_NO_AUTO_CLEAR |
                                       SSL_SESS_CACHE_NO_INTERNAL_STORE);

    if (SSL_CTX_use_certificate_file(ctx.get(), m_certFile.c_str(), SSL_FILETYPE_PEM) < 0)
    {
        RUNTIME_CORE_RUN_WARNING_LOG("Failed to load server certificate '{}'",
                                     m_certFile.c_str());
        LogSslError("loading server certificate");
        return -1;
    }
    if (SSL_CTX_use_PrivateKey_file(ctx.get(), m_keyFile.c_str(), SSL_FILETYPE_PEM) < 0)
    {
        RUNTIME_CORE_RUN_WARNING_LOG("Failed to load server private key '{}'",
                                     m_keyFile.c_str());
        LogSslError("loading server private key");
        return -1;
    }
    if (SSL_CTX_check_private_key(ctx.get()) != 1)
    {
        LogSslError("checking private key");
        return -1;
    }

    if (!m_caFile.isEmpty() &&
        SSL_CTX_load_verify_locations(ctx.get(), m_caFile.c_str(), nullptr) != 1)
    {
        RUNTIME_CORE_RUN_WARNING_LOG("Failed to load CA certificate '{}'", m_caFile.c_str());
        LogSslError("loading CA certificate");
        return -1;
    }

    m_sslCtx = std::move(ctx);
    return 0;
}

std::int32_t runtime::CHttpsSyncAcceptor::OnInit() noexcept
{
    if (runtime::ServiceReactor::OnInit())
    {
        return -1;
    }

    if (InitSslContext() != 0)
    {
        return -1;
    }

    assert(!m_pAcceptor);
    m_pAcceptor.reset(new (std::nothrow) CHttpAcceptor<CHttpsSyncAcceptor>(*this));
    if (!m_pAcceptor)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to allocate HTTPS acceptor");
        return -1;
    }

    if (m_pAcceptor->Open(m_strIpAddr, m_nPortNo))
    {
        RUNTIME_CORE_RUN_WARNING_LOG("HTTPS acceptor open failed on {}:{}",
                                     m_strIpAddr.c_str(), m_nPortNo);
        m_pAcceptor.reset();
        return -1;
    }

    RUNTIME_CORE_RUN_INFO_LOG("HTTPS acceptor initialized on {}:{}",
                              m_strIpAddr.c_str(), m_nPortNo);
    return 0;
}

std::int32_t runtime::CHttpsSyncAcceptor::OnExit() noexcept
{
    if (m_pAcceptor)
    {
        m_pAcceptor->Close();
        m_pAcceptor.reset();
    }
    m_sslCtx.reset();
    return runtime::ServiceReactor::OnExit();
}

void runtime::CHttpsSyncAcceptor::OnAccept(const runtime::socket::handle_type handle) noexcept
{
    OnAcceptSocket(runtime::socket::UniqueSocket(handle));
}

void runtime::CHttpsSyncAcceptor::OnAcceptSocket(runtime::socket::UniqueSocket&& socket) noexcept
{
    if (!m_sslCtx)
    {
        RUNTIME_CORE_RUN_WARNING_LOG("SSL context is null in HTTPS accept");
        return;
    }

    SSL* ssl = SSL_new(m_sslCtx.get());
    if (!ssl)
    {
        LogSslError("creating per-connection SSL object");
        return;
    }

    runtime::CNewHttpsReqMsg msg;
    msg.m_pSsl = ssl;
    msg.m_handle = socket.Get();
    msg.m_nPortNo = m_nPortNo;

    if (this->SendMsg(msg, runtime::MessageAddress(m_nTaskType, m_nTaskID)))
    {
        RUNTIME_CORE_RUN_WARNING_LOG("send HTTPS socket handle to dispatcher failed");
        SSL_free(ssl);
    }
    else
    {
        static_cast<void>(socket.Release());
    }
}
