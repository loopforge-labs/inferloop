// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/project_assert.h"

/**
 * @brief Constructs a decode context from a buffer.
 * 
 * @param buffer Pointer to buffer (may be nullptr if size==0)
 * @param size Size of buffer in bytes
 * 
 * @pre buffer != nullptr || size == 0
 * @note If buffer is nullptr, size is forced to 0 to prevent UB
 */
inline runtime::DecodeContext::DecodeContext(const char* buffer, const std::size_t size) noexcept
    : m_size((buffer == nullptr) ? 0 : size)  // P1-FIX (ISSUE-VARINT-5): Force size=0 for nullptr
    , m_begin(buffer)
    , m_curBuf(buffer)
{
#if !defined(NDEBUG)
    // In Debug mode, assert the precondition
    RUNTIME_CORE_ASSERT(buffer != nullptr || size == 0);
#endif
}

inline void runtime::DecodeContext::AddOffset(const std::size_t size) noexcept
{
    m_curBuf += size;
}

inline const char* runtime::DecodeContext::End() const noexcept
{
    return m_begin + m_size;
}

inline const char* runtime::DecodeContext::getCurBuf() const noexcept
{
    return m_curBuf;
}

inline std::size_t runtime::DecodeContext::getCurOffset() const noexcept
{
    return static_cast<std::size_t>(m_curBuf - m_begin);
}

RUNTIME_CORE_FORCE_INLINE inline std::size_t runtime::DecodeContext::getCurBufLen() const noexcept
{
    // P0-FIX (CODEC-001): Prevent unsigned overflow from pointer out-of-range.
    // Hot path is the simple subtraction; the diagnostic + log lives in the
    // out-of-line DecodeContext::LogCurBufOutOfRange() so the inlined body does
    // not bring the fmt formatter (or its template instantiations) into every
    // call site. Per-message decoders call getCurBufLen() many times; pre-fix
    // perf showed 4.45% of subscriber CPU here plus ~3-4% in fmt parsing.
    if (RUNTIME_CORE_UNLIKELY(m_curBuf < m_begin || m_curBuf > m_begin + m_size))
    {
        this->LogCurBufOutOfRange();
        return 0;
    }
    return static_cast<std::size_t>((m_begin + m_size) - m_curBuf);
}