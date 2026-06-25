// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstddef>

#include "runtime_core/export.h"


namespace runtime
{
    class DecodeContext
    {
    public:
        DecodeContext(const char* buffer, std::size_t size) noexcept;

        void AddOffset(std::size_t size) noexcept;
        [[nodiscard]] const char* End() const noexcept;
        [[nodiscard]] const char* getCurBuf() const noexcept;
        [[nodiscard]] std::size_t getCurOffset() const noexcept;
        [[nodiscard]] std::size_t getCurBufLen() const noexcept;

    private:
        // Out-of-range diagnostic kept off the hot path so getCurBufLen()
        // stays a small inlinable body. Defined out-of-line in the .cpp so
        // it does not pull fmt headers into every translation unit that
        // touches the codec.
        RUNTIME_CORE_EXPORT void LogCurBufOutOfRange() const noexcept;

    private:
        const std::size_t m_size;
        const char* m_begin;
        const char* m_curBuf;
    };
} // namespace runtime
#include "runtime_core/message_encoding/decode_context.inl"
