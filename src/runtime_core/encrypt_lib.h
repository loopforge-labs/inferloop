// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstddef>
#include <cstdint>

#include "runtime_core/export.h"

typedef struct evp_cipher_ctx_st EVP_CIPHER_CTX;
typedef struct evp_cipher_st EVP_CIPHER;

namespace runtime
{
    constexpr std::size_t kBlockDigestLength = 32;   // SHA-256
    constexpr std::size_t kEnvelopeKeyLength = 32;   // AES-256
    constexpr std::size_t kGcmIvLength = 12;
    constexpr std::size_t kGcmTagLength = 16;

    [[nodiscard]] RUNTIME_CORE_EXPORT bool InitOpenSsl() noexcept;
    RUNTIME_CORE_EXPORT void ExitOpenSsl() noexcept;

    struct RUNTIME_CORE_EXPORT CipherContext
    {
        EVP_CIPHER_CTX* cipherCtx{nullptr};
        EVP_CIPHER* cipher{nullptr};
    };

    [[nodiscard]] RUNTIME_CORE_EXPORT bool InitCipherContext(
        CipherContext& ctx,
        const char* cipherName = "AES-256-GCM") noexcept;

    RUNTIME_CORE_EXPORT void DestroyCipherContext(CipherContext& ctx) noexcept;

    [[nodiscard]] RUNTIME_CORE_EXPORT unsigned char* Encrypt(
        std::size_t& outLen,
        const unsigned char* plain,
        std::size_t plainLen,
        const unsigned char* envelopeKey,
        CipherContext& ctx,
        const unsigned char* aad = nullptr,
        std::size_t aadLen = 0) noexcept;

    [[nodiscard]] RUNTIME_CORE_EXPORT unsigned char* Decrypt(
        std::size_t& outLen,
        const unsigned char* cipher,
        std::size_t cipherLen,
        const unsigned char* envelopeKey,
        CipherContext& ctx,
        const unsigned char* aad = nullptr,
        std::size_t aadLen = 0) noexcept;

    RUNTIME_CORE_EXPORT void DigestImpl(const void* data, std::uint32_t len, unsigned char* digest) noexcept;
    void Digest(const void* data, std::uint32_t len, unsigned char* digest) noexcept;
} // namespace runtime

#include "runtime_core/encrypt_lib.inl"
