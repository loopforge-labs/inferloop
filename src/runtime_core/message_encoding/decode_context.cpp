// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/message_encoding/decode_context.h"

namespace runtime
{
    void DecodeContext::LogCurBufOutOfRange() const noexcept
    {
        (void)m_curBuf;
        (void)m_begin;
        (void)m_size;
    }
} // namespace runtime
