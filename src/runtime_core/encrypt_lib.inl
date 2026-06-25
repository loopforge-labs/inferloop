// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

inline void runtime::Digest(const void* data, const std::uint32_t len, unsigned char* digest) noexcept
{
    DigestImpl(data, len, digest);
}
