#pragma once

inline void runtime::Digest(const void* data, const std::uint32_t len, unsigned char* digest) noexcept
{
    DigestImpl(data, len, digest);
}
