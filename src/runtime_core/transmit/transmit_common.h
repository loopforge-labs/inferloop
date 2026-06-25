// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/log.h"
namespace runtime
{
    class Message;
    /**
     * @brief Message parsing status codes
     */
    enum class PARSE_STATUS : std::int32_t
    {
        kSuccess,           // Parsing successful, byte count is valid
        kObjectDeleted,     // Parsed but object was deleted; no further access
        kFailure,           // Parsing failed (e.g. format error)
        kNotEnoughData      // Insufficient data; more bytes needed
    };

    /**
     * @brief ProcMsg return status codes
     *
     * @note In the retained receive path, `kNeedMoreData` means the current
     *       buffer only contains a partial message and the caller should keep reading.
     */
    enum class PROC_MSG_RESULT : std::int32_t
    {
        kSuccess = 0,         // All received data processed; ready for next recv
        kNeedMoreData = 1,    // Partial message received; need more data
        kError = -1,          // Protocol parse error, buffer overflow, or other failure
        kObjectDeleted = -2   // Object deleted during processing; 'this' is INVALID
    };

    /**
     * @brief Result structure for message parsing
     *
     * @note m_byteCount semantic clarification:
     *       - kSuccess/kFailure/kObjectDeleted: bytes consumed from buffer
     *       - kNotEnoughData: ADDITIONAL bytes needed (not total, not consumed)
     *
     * @example kNotEnoughData usage:
     *     Buffer has 10 bytes, protocol needs minimum 20 bytes for a complete message
     *     → return {kNotEnoughData, 10 (additional bytes needed), nullptr}
     *     → Total required = 10 (current) + 10 (additional) = 20 bytes
     */
    struct SMessageParseResult
    {
        PARSE_STATUS m_status;     // Parsing status
        std::uint32_t m_byteCount; // Fits into 32 bits (single message < 4GB)
        // Semantic by status:
        // - kSuccess: bytes consumed from buffer (must be > 0)
        // - kNotEnoughData: additional bytes needed (not total bytes)
        // - kFailure: typically 0 (no bytes consumed before error)
        // - kObjectDeleted: bytes consumed before object deletion
        
        Message* m_msg = nullptr; // Parsed message (optional, typically used by kSuccess)
    };

    /**
     * @brief Send operation status codes
     * 
     * @note Critical semantic distinction:
     *       - kFailed: Network error, MUST trigger disconnect handling (OnMessageHandlerError)
     *       - kFull: Send queue full, message discarded but connection still valid
     *                    SHOULD NOT trigger disconnect handling
     * 
     * @example Upper layer handling:
     *       auto status = SendHandlerMessage(buffer, len);
     *       if (status == SEND_STATUS::kFailed) {
     *           OnMessageHandlerError();  // Disconnect
     *       } else if (status == SEND_STATUS::kFull) {
     *           RUNTIME_CORE_RUN_WARNING_LOG("Message dropped: queue full");  // Just log
     *       }
     */
    enum class SEND_STATUS : std::int32_t
    {
        kWaiting = -2,         // Blocked (EAGAIN/EWOULDBLOCK); retry later
        kFailed = -1,          // Network error or socket closed; disconnect
        kSucceed = 0,          // Send completed immediately
        kPushed = 1,           // Buffered in the send queue
        kFull = 2,             // Send queue full; message dropped (connection still alive)
        kMallocFailed = 3,     // Memory allocation failed
        kEncodeFailed = 4,     // Message encoding failed
        kHandleNotFound = 5    // No matching handler found
    };
} // namespace runtime
