// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/log.h"
#include "runtime_core/os/os_def.h"
#include "runtime_core/transmit/transmit_common.h"

namespace runtime
{
    /**
     * @brief Base class for IO handlers that wraps and extends reactor functionality
     *
     * This template class provides common IO buffer management and message processing
     * capabilities on top of a reactor handler implementation.
     *
     * @tparam REACTOR_HANDLER The underlying reactor implementation to extend
     */
    template <typename REACTOR_HANDLER>
    class IoHandlerBase : public REACTOR_HANDLER
    {
    public:
        /**
         * @brief Constructs an IO handler with reactor-specific arguments
         * @param args Arguments forwarded to the REACTOR_HANDLER constructor
         */
        template <typename... Args>
        IoHandlerBase(Args&&... args) noexcept;

        /**
         * @brief Destructor that ensures proper cleanup of resources
         */
        ~IoHandlerBase() noexcept override;

        /**
         * @brief Initializes the IO handler with a message buffer
         * @param msgBufSize Size of the message buffer to allocate
         * @return 0 on success, negative value on error
         */
        std::int32_t Init(const std::size_t msgBufSize) noexcept;

        /**
         * @brief Cleanup and release resources (frees the message buffer)
         *
         * @note MUST be called in the same thread that called Init() to avoid
         *       cross-thread memory deallocation with thread-local allocators
         */
        void Exit() noexcept;

        /**
         * @brief Resets the handler state for reuse
         */
        inline void Reset() noexcept;

        /**
         * @brief Processes received data from the message buffer
         * @param receivedBytes Number of bytes received
         * @return PROC_MSG_RESULT status code:
         *         - kSuccess: All data processed successfully
         *         - kNeedMoreData: Partial message, need more recv
         *         - kError: Parsing error or buffer overflow
         *         - kObjectDeleted: Object deleted, 'this' is INVALID
         *
         * @warning If return is kObjectDeleted, this object has been destroyed
         *          and 'this' is INVALID. Caller MUST immediately return WITHOUT
         *          accessing any members or calling any methods.
         */
        PROC_MSG_RESULT ProcMsg(const std::int32_t receivedBytes) noexcept;

        /**
         * @brief Gets the current message buffer position
         * @return Pointer to the current position in the message buffer
         */
        [[nodiscard]] inline char* getCurBuf() noexcept;

        /**
         * @brief Gets the available length in the current buffer
         * @return Number of bytes available in the current buffer
         */
        [[nodiscard]] inline std::size_t getCurBufLen() const noexcept;

        /**
         * @brief Gets the currently buffered unread bytes.
         * @return Number of bytes buffered in the read path awaiting parsing/consumption.
         */
        [[nodiscard]] inline std::size_t getBufferedBytes() const noexcept;

    private:
        char* m_msgBuf;           // Message buffer storage
        std::size_t m_msgBufSize; // Total size of message buffer
        std::size_t m_front;      // Current position in the buffer

        // Maximum buffer size to prevent OOM attacks from malicious protocols
        // 64MB should be sufficient for any reasonable protocol message
        static constexpr std::size_t K_MAX_MSG_BUFFER_SIZE = 64 * 1024 * 1024;
    };
} // namespace runtime
#include "runtime_core/transmit/io_handler_base.inl"
