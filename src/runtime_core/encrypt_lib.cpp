// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/encrypt_lib.h"

#include <cstdlib>
#include <cstring>
#include <limits>

#include <openssl/core_names.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/params.h>
#include <openssl/rand.h>
#include <openssl/sha.h>

#include "runtime_core/log.h"

namespace
{
    constexpr unsigned char kDefaultGcmAad[] = {
        0x4d, 0x23, 0xc3, 0xce, 0xc3, 0x34, 0xb4, 0x9b,
        0xdb, 0x37, 0x0c, 0x43, 0x7f, 0xec, 0x78, 0xde};

    void LogOpenSslError(const char* prefix) noexcept
    {
        unsigned long err = ERR_get_error();
        if (err == 0)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("{}: no OpenSSL error available", prefix);
            return;
        }

        char buffer[256];
        ERR_error_string_n(err, buffer, sizeof(buffer));
        RUNTIME_CORE_RUN_ERROR_LOG("{}: [0x{:X}] {}", prefix, err, buffer);

        while ((err = ERR_get_error()) != 0)
        {
            ERR_error_string_n(err, buffer, sizeof(buffer));
            RUNTIME_CORE_RUN_ERROR_LOG("{}: additional [0x{:X}] {}", prefix, err, buffer);
        }
    }
} // namespace

bool runtime::InitOpenSsl() noexcept
{
    constexpr unsigned long kInitOptions =
        OPENSSL_INIT_LOAD_CONFIG | OPENSSL_INIT_LOAD_CRYPTO_STRINGS;
    if (OPENSSL_init_crypto(kInitOptions, nullptr) != 1)
    {
        LogOpenSslError("OPENSSL_init_crypto failed");
        return false;
    }
    return true;
}

void runtime::ExitOpenSsl() noexcept
{
    // OpenSSL 1.1+ / 3.x manages process-wide cleanup automatically.
}

bool runtime::InitCipherContext(CipherContext& ctx, const char* cipherName) noexcept
{
    ctx.cipherCtx = EVP_CIPHER_CTX_new();
    if (!ctx.cipherCtx)
    {
        LogOpenSslError("EVP_CIPHER_CTX_new failed");
        return false;
    }

    ctx.cipher = EVP_CIPHER_fetch(nullptr, cipherName, nullptr);
    if (!ctx.cipher)
    {
        EVP_CIPHER_CTX_free(ctx.cipherCtx);
        ctx.cipherCtx = nullptr;
        LogOpenSslError("EVP_CIPHER_fetch failed");
        return false;
    }
    return true;
}

void runtime::DestroyCipherContext(CipherContext& ctx) noexcept
{
    if (ctx.cipher)
    {
        EVP_CIPHER_free(ctx.cipher);
        ctx.cipher = nullptr;
    }
    if (ctx.cipherCtx)
    {
        EVP_CIPHER_CTX_free(ctx.cipherCtx);
        ctx.cipherCtx = nullptr;
    }
}

unsigned char* runtime::Encrypt(std::size_t& outLen,
                                const unsigned char* plain,
                                const std::size_t plainLen,
                                const unsigned char* envelopeKey,
                                CipherContext& ctx,
                                const unsigned char* aad,
                                const std::size_t aadLen) noexcept
{
    outLen = 0;
    if (!plain || plainLen == 0 || !envelopeKey || !ctx.cipherCtx || !ctx.cipher)
    {
        return nullptr;
    }
    if (plainLen > static_cast<std::size_t>(std::numeric_limits<int>::max()) ||
        aadLen > static_cast<std::size_t>(std::numeric_limits<int>::max()))
    {
        return nullptr;
    }

    unsigned char iv[kGcmIvLength]{};
    if (RAND_bytes(iv, static_cast<int>(sizeof(iv))) != 1)
    {
        LogOpenSslError("RAND_bytes failed");
        return nullptr;
    }

    std::size_t ivLen = kGcmIvLength;
    OSSL_PARAM params[] = {
        OSSL_PARAM_construct_size_t(OSSL_CIPHER_PARAM_AEAD_IVLEN, &ivLen),
        OSSL_PARAM_END};

    const unsigned char* aadData = aad ? aad : kDefaultGcmAad;
    const int aadSize = aad ? static_cast<int>(aadLen) : static_cast<int>(sizeof(kDefaultGcmAad));

    if (EVP_EncryptInit_ex2(ctx.cipherCtx, ctx.cipher, envelopeKey, iv, params) != 1)
    {
        LogOpenSslError("EVP_EncryptInit_ex2 failed");
        return nullptr;
    }

    int tmpLen = 0;
    if (EVP_EncryptUpdate(ctx.cipherCtx, nullptr, &tmpLen, aadData, aadSize) != 1)
    {
        LogOpenSslError("EVP_EncryptUpdate aad failed");
        return nullptr;
    }

    const std::size_t allocSize = kGcmIvLength + plainLen + kGcmTagLength;
    auto* out = static_cast<unsigned char*>(std::malloc(allocSize));
    if (!out)
    {
        return nullptr;
    }

    std::memcpy(out, iv, kGcmIvLength);
    int writtenLen = 0;
    if (EVP_EncryptUpdate(ctx.cipherCtx,
                          out + kGcmIvLength,
                          &writtenLen,
                          plain,
                          static_cast<int>(plainLen)) != 1)
    {
        std::free(out);
        LogOpenSslError("EVP_EncryptUpdate plain failed");
        return nullptr;
    }

    if (EVP_EncryptFinal_ex(ctx.cipherCtx, out + kGcmIvLength + writtenLen, &tmpLen) != 1)
    {
        std::free(out);
        LogOpenSslError("EVP_EncryptFinal_ex failed");
        return nullptr;
    }

    unsigned char tag[kGcmTagLength]{};
    OSSL_PARAM getParams[] = {
        OSSL_PARAM_construct_octet_string(OSSL_CIPHER_PARAM_AEAD_TAG, tag, sizeof(tag)),
        OSSL_PARAM_END};
    if (EVP_CIPHER_CTX_get_params(ctx.cipherCtx, getParams) != 1)
    {
        std::free(out);
        LogOpenSslError("EVP_CIPHER_CTX_get_params tag failed");
        return nullptr;
    }

    std::memcpy(out + kGcmIvLength + plainLen, tag, kGcmTagLength);
    outLen = allocSize;
    return out;
}

unsigned char* runtime::Decrypt(std::size_t& outLen,
                                const unsigned char* cipher,
                                const std::size_t cipherLen,
                                const unsigned char* envelopeKey,
                                CipherContext& ctx,
                                const unsigned char* aad,
                                const std::size_t aadLen) noexcept
{
    outLen = 0;
    if (!cipher || !envelopeKey || !ctx.cipherCtx || !ctx.cipher ||
        cipherLen < (kGcmIvLength + kGcmTagLength))
    {
        return nullptr;
    }
    if (cipherLen > static_cast<std::size_t>(std::numeric_limits<int>::max()) ||
        aadLen > static_cast<std::size_t>(std::numeric_limits<int>::max()))
    {
        return nullptr;
    }

    const unsigned char* iv = cipher;
    const unsigned char* ciphertext = cipher + kGcmIvLength;
    const std::size_t ciphertextLen = cipherLen - kGcmIvLength - kGcmTagLength;
    const unsigned char* tag = cipher + cipherLen - kGcmTagLength;

    std::size_t ivLen = kGcmIvLength;
    OSSL_PARAM params[] = {
        OSSL_PARAM_construct_size_t(OSSL_CIPHER_PARAM_AEAD_IVLEN, &ivLen),
        OSSL_PARAM_END};

    if (EVP_DecryptInit_ex2(ctx.cipherCtx, ctx.cipher, envelopeKey, iv, params) != 1)
    {
        LogOpenSslError("EVP_DecryptInit_ex2 failed");
        return nullptr;
    }

    const unsigned char* aadData = aad ? aad : kDefaultGcmAad;
    const int aadSize = aad ? static_cast<int>(aadLen) : static_cast<int>(sizeof(kDefaultGcmAad));

    int tmpLen = 0;
    if (EVP_DecryptUpdate(ctx.cipherCtx, nullptr, &tmpLen, aadData, aadSize) != 1)
    {
        LogOpenSslError("EVP_DecryptUpdate aad failed");
        return nullptr;
    }

    const std::size_t allocSize = ciphertextLen ? ciphertextLen : 1;
    auto* out = static_cast<unsigned char*>(std::malloc(allocSize));
    if (!out)
    {
        return nullptr;
    }

    int plainLen = 0;
    if (EVP_DecryptUpdate(ctx.cipherCtx,
                          out,
                          &plainLen,
                          ciphertext,
                          static_cast<int>(ciphertextLen)) != 1)
    {
        std::free(out);
        LogOpenSslError("EVP_DecryptUpdate cipher failed");
        return nullptr;
    }

    OSSL_PARAM tagParams[] = {
        OSSL_PARAM_construct_octet_string(OSSL_CIPHER_PARAM_AEAD_TAG,
                                          const_cast<unsigned char*>(tag),
                                          kGcmTagLength),
        OSSL_PARAM_END};
    if (EVP_CIPHER_CTX_set_params(ctx.cipherCtx, tagParams) != 1)
    {
        std::free(out);
        LogOpenSslError("EVP_CIPHER_CTX_set_params tag failed");
        return nullptr;
    }

    if (EVP_DecryptFinal_ex(ctx.cipherCtx, out + plainLen, &tmpLen) != 1)
    {
        OPENSSL_cleanse(out, allocSize);
        std::free(out);
        LogOpenSslError("EVP_DecryptFinal_ex auth failed");
        return nullptr;
    }

    outLen = static_cast<std::size_t>(plainLen + tmpLen);
    return out;
}

void runtime::DigestImpl(const void* data, const std::uint32_t len, unsigned char* digest) noexcept
{
    SHA256(static_cast<const unsigned char*>(data), len, digest);
}
