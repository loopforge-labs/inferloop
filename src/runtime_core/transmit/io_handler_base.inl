// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/project_assert.h"

#include "runtime_core/utils/math_utils.h"
#include "runtime_core/os/os_last_error.h"

#include "runtime_core/os/os_socket.h"
#include "runtime_core/transmit/transmit_common.h"
#include "io_handler_base.h"

#include "runtime_core/log.h"

template <typename REACTOR_HANDLER>
template <typename... Args>
runtime::IoHandlerBase<REACTOR_HANDLER>::IoHandlerBase(Args&&... args) noexcept
    : REACTOR_HANDLER(std::forward<Args>(args)...)
    , m_msgBuf(nullptr)
    , m_msgBufSize(0)
    , m_front(0)
{
}

template <typename REACTOR_HANDLER>
runtime::IoHandlerBase<REACTOR_HANDLER>::~IoHandlerBase() noexcept
{
    if (m_msgBuf)
    {
        RUNTIME_CORE_SIZE_FREE(m_msgBuf, m_msgBufSize);
    }
}

template <typename REACTOR_HANDLER>
void runtime::IoHandlerBase<REACTOR_HANDLER>::Exit() noexcept
{
    if (m_msgBuf)
    {
        RUNTIME_CORE_SIZE_FREE(m_msgBuf, m_msgBufSize);
        m_msgBuf = nullptr;
        m_msgBufSize = 0;
        m_front = 0;
    }
}

template <typename REACTOR_HANDLER>
std::int32_t runtime::IoHandlerBase<REACTOR_HANDLER>::Init(const std::size_t msgBufSize) noexcept
{
    // Early validation: zero buffer size
    if (RUNTIME_CORE_UNLIKELY(msgBufSize == 0))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Init failed: buffer size is zero");
        return -1;
    }

    // If already initialized with same size, just reset and reuse
    if (m_msgBuf && m_msgBufSize == msgBufSize)
    {
        Reset();
        return 0;  // Success path: no log
    }

    // If size changed or first initialization, (re)allocate
    if (m_msgBuf)
    {
        RUNTIME_CORE_SIZE_FREE(m_msgBuf, m_msgBufSize);
        m_msgBuf = nullptr;
        m_msgBufSize = 0;
    }

    m_msgBuf = static_cast<char*>(RUNTIME_CORE_SIZE_MALLOC(msgBufSize));
    if (RUNTIME_CORE_UNLIKELY(!m_msgBuf))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Init failed: memory allocation of {} bytes failed", msgBufSize);
        return -1;
    }

    m_msgBufSize = msgBufSize;
    m_front = 0;
    return 0;  // Success path: no log
}

template <typename REACTOR_HANDLER>
inline void runtime::IoHandlerBase<REACTOR_HANDLER>::Reset() noexcept
{
    m_front = 0;
}

// clang-format off

template <typename REACTOR_HANDLER>
runtime::PROC_MSG_RESULT runtime::IoHandlerBase<REACTOR_HANDLER>::ProcMsg(const std::int32_t receivedBytes) noexcept
{
    // Ensure that the message buffer is not null
    RUNTIME_CORE_ASSERT(m_msgBuf);
    RUNTIME_CORE_ASSERT(receivedBytes >= 0);

    // Validate receivedBytes (defense-in-depth for release builds)
    if (RUNTIME_CORE_UNLIKELY(receivedBytes < 0))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("ProcMsg: negative receivedBytes={}", receivedBytes);
        return PROC_MSG_RESULT::kError;
    }

    // Overflow-safe check: ensure new data fits in buffer
    const std::size_t bytesToAdd = static_cast<std::size_t>(receivedBytes);
    if (RUNTIME_CORE_UNLIKELY(bytesToAdd > m_msgBufSize - m_front))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("ProcMsg: buffer overflow! receivedBytes={}, m_front={}, m_msgBufSize={}",
                          receivedBytes, m_front, m_msgBufSize);
        return PROC_MSG_RESULT::kError;
    }

    m_front += bytesToAdd;

    // Start and end pointers for the message buffer
    char* startMsgBuf = m_msgBuf;
    const char* endMsgBuf = startMsgBuf + m_front;

    // Process the message in a loop
    for (;;)
    {
        // Parse the message from the buffer
        const auto parseResult = this->OnParseMessage(startMsgBuf, static_cast<std::size_t>(endMsgBuf - startMsgBuf));

        switch (parseResult.m_status)
        {
            case runtime::PARSE_STATUS::kSuccess:
            {
                // Prevent infinite loop: protocol implementation MUST consume at least 1 byte
                // This check protects Release builds from buggy OnParseMessage implementations
                if (RUNTIME_CORE_UNLIKELY(parseResult.m_byteCount == 0))
                {
                    RUNTIME_CORE_RUN_ERROR_LOG("ProcMsg: OnParseMessage returned SUCCESS but consumed 0 bytes - "
                                      "protocol implementation bug (infinite loop prevention)");
                    return PROC_MSG_RESULT::kError;
                }

                RUNTIME_CORE_ASSERT(parseResult.m_byteCount > 0);

                // Successfully parsed a message, move the buffer start position forward
                startMsgBuf += parseResult.m_byteCount;

                // Defensive check: prevent buffer over-read (protocol implementation bug)
                if (RUNTIME_CORE_UNLIKELY(startMsgBuf > endMsgBuf))
                {
                    RUNTIME_CORE_RUN_ERROR_LOG("ProcMsg: OnParseMessage consumed more bytes ({}) than available ({})",
                                      parseResult.m_byteCount, 
                                      endMsgBuf - (startMsgBuf - parseResult.m_byteCount));
                    return PROC_MSG_RESULT::kError;
                }

                RUNTIME_CORE_ASSERT(startMsgBuf <= endMsgBuf);

                // If all data has been processed, reset and return success
                if (RUNTIME_CORE_LIKELY(startMsgBuf == endMsgBuf))
                {
                    m_front = 0;
                    return PROC_MSG_RESULT::kSuccess;
                }
                break;
            }
            case runtime::PARSE_STATUS::kNotEnoughData:
            {
                // Handle the case where data is insufficient to parse a complete message
                const std::size_t remainingData = static_cast<std::size_t>(endMsgBuf - startMsgBuf);
                const std::size_t additionalNeeded = parseResult.m_byteCount;

                // Overflow-safe check: use subtraction instead of addition
                // Check if: additionalNeeded + remainingData <= m_msgBufSize
                // Rewritten as: additionalNeeded <= m_msgBufSize - remainingData (no overflow)
                if (additionalNeeded <= m_msgBufSize - remainingData)
                {
                    // Buffer is large enough, compact remaining data to front
                    if (startMsgBuf > m_msgBuf)
                    {
                        m_front = remainingData;
                        std::memmove(m_msgBuf, startMsgBuf, m_front);
                    }
                    return PROC_MSG_RESULT::kNeedMoreData;
                }

                // Need to reallocate: compute new capacity with overflow protection
                // Overflow-safe: check before addition
                if (RUNTIME_CORE_UNLIKELY(additionalNeeded > K_MAX_MSG_BUFFER_SIZE - remainingData))
                {
                    RUNTIME_CORE_RUN_ERROR_LOG("ProcMsg: requested buffer size exceeds limit! "
                                      "remaining={}, additional={}, max={}",
                                      remainingData, additionalNeeded, K_MAX_MSG_BUFFER_SIZE);
                    return PROC_MSG_RESULT::kError;
                }

                const std::size_t newRequiredCapacity = remainingData + additionalNeeded;

                // Additional sanity check: enforce upper limit
                if (RUNTIME_CORE_UNLIKELY(newRequiredCapacity > K_MAX_MSG_BUFFER_SIZE))
                {
                    RUNTIME_CORE_RUN_ERROR_LOG("ProcMsg: buffer reallocation exceeds max size! "
                                      "required={}, max={}", newRequiredCapacity, K_MAX_MSG_BUFFER_SIZE);
                    return PROC_MSG_RESULT::kError;
                }

                // Allocate new buffer BEFORE modifying state (exception-safe pattern)
                char* newMsgBuf = static_cast<char*>(RUNTIME_CORE_SIZE_MALLOC(newRequiredCapacity));
                if (RUNTIME_CORE_UNLIKELY(!newMsgBuf))
                {
                    RUNTIME_CORE_SYS_ERROR_LOG("ProcMsg: memory allocation failed, size={}", newRequiredCapacity);
                    return PROC_MSG_RESULT::kError;  // State unchanged on failure
                }

                // Copy existing data to new buffer
                if (remainingData > 0)
                {
                    std::memcpy(newMsgBuf, startMsgBuf, remainingData);
                }

                // Only modify state AFTER allocation succeeds (transactional)
                const std::size_t oldBufferSize = m_msgBufSize;
                RUNTIME_CORE_SIZE_FREE(m_msgBuf, oldBufferSize);
                m_msgBuf = newMsgBuf;
                m_msgBufSize = newRequiredCapacity;
                m_front = remainingData;

                return PROC_MSG_RESULT::kNeedMoreData;
            }
            case runtime::PARSE_STATUS::kObjectDeleted:
            {
                // CRITICAL: The underlying object has deleted itself during OnParseMessage().
                // At this point, 'this' pointer is INVALID (dangling).
                // Return kObjectDeleted immediately WITHOUT accessing any members.
                // Caller MUST check return value and immediately return without accessing 'this'.
                return PROC_MSG_RESULT::kObjectDeleted;
            }
            case runtime::PARSE_STATUS::kFailure:
            {
                // Return failure for any other parsing errors
                return PROC_MSG_RESULT::kError;
            }
            default:
            {
                // Return failure for any other parsing errors
                return PROC_MSG_RESULT::kError;
            }
        }
    }
}
// clang-format on

template <typename REACTOR_HANDLER>
inline char* runtime::IoHandlerBase<REACTOR_HANDLER>::getCurBuf() noexcept
{
    return m_msgBuf + m_front;
}

template <typename REACTOR_HANDLER>
inline std::size_t runtime::IoHandlerBase<REACTOR_HANDLER>::getCurBufLen() const noexcept
{
    RUNTIME_CORE_ASSERT(m_front <= m_msgBufSize && "Buffer overflow detected");

    // Use saturating subtraction for release builds to prevent underflow
    return (m_front <= m_msgBufSize) ? (m_msgBufSize - m_front) : 0;
}

template <typename REACTOR_HANDLER>
inline std::size_t runtime::IoHandlerBase<REACTOR_HANDLER>::getBufferedBytes() const noexcept
{
    RUNTIME_CORE_ASSERT(m_front <= m_msgBufSize && "Buffer overflow detected");
    return (m_front <= m_msgBufSize) ? m_front : 0;
}
