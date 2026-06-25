// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

// Experimental IO handler with backpressure hooks.
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#endif

#pragma once

#include "runtime_core/transmit/transmit_common.h"
#include "runtime_core/os/os_socket.h"
#include "runtime_core/container/size_unbound_queue.h"
#include "runtime_core/transmit/io_handler_base.h"
#include <sys/uio.h>
#include <errno.h>

namespace runtime
{
    template <typename REACTOR_HANDLER>
    class CIflIoHandler : public IoHandlerBase<REACTOR_HANDLER>
    {
        // Queue capacity based on bytes for the retained Linux server path.
        static constexpr std::size_t K_HIGH_WATER_MARK_DEFAULT = 64 * 1024;

        class CSendingMessageQueueItem
        {
        public:
            explicit CSendingMessageQueueItem(std::size_t size) noexcept;
            CSendingMessageQueueItem(std::size_t size, std::size_t offset) noexcept;

            inline std::size_t getSize() const noexcept;
            inline char* getBuffer() noexcept;

            inline std::size_t getOriSize() const noexcept;
            inline char* getOriBuffer() noexcept;

            inline void ResetOffset() noexcept;
            inline void AdvanceOffset(std::size_t bytes) noexcept;
            inline std::size_t getOffset() const noexcept;

            CSendingMessageQueueItem* m_next = nullptr;

        private:
            const std::size_t m_size;
            std::size_t m_offset;

            char m_buffer[0];
        };

    public:
        template <typename... Args>
        CIflIoHandler(Args&&... args) noexcept;
        
        template <typename... Args>
        CIflIoHandler(std::size_t highWaterMark, Args&&... args) noexcept;

        ~CIflIoHandler() noexcept override;

        void HandleInput() noexcept override final;
        void HandleOutput() noexcept override final;

        [[nodiscard]] SEND_STATUS SendHandlerMessage(const char* buffer, std::size_t bufferLen) noexcept;
        void setSendQueueHighWaterMarkBytes(std::size_t bytes) noexcept;
        void setSendQueueLowWaterMarkBytes(std::size_t bytes) noexcept;
        void FreeCache() noexcept;
        inline std::int32_t RegisterHandler(runtime::socket::react_mask_t mask) noexcept;
        inline std::int32_t UnregisterHandler(runtime::socket::react_mask_t mask) noexcept;

        /**
         * @brief Closes the handler and releases resources
         * @return true if graceful shutdown (self-delete), false if immediate (caller deletes)
         */
        [[nodiscard]] bool Close() noexcept;
        void CloseDirect() noexcept;

        /**
         * @brief Get current send queue size in bytes
         * @return Current queue size
         */
        [[nodiscard]] inline std::size_t getSendQueueBytes() const noexcept
        {
            return m_queueBytes;
        }

    protected:
        inline std::uint32_t getCachedMessageNum() noexcept;

    private:
        inline void OnNetworkErrorProc() noexcept;
        inline void CheckLowWatermark(std::size_t prevBytes) noexcept;

        SEND_STATUS SendMessageImpl(CSendingMessageQueueItem* item) noexcept;
        SEND_STATUS SendQueueBatch() noexcept;
        runtime::socket::s_size_t SendMsgV(const struct iovec* iov, std::size_t iovcnt) noexcept;
        std::size_t FillIovecs(struct iovec* out_iov, std::size_t max_iov, std::size_t& out_bytes) noexcept;
        void ConsumeQueueBytes(std::size_t bytes) noexcept;
        runtime::SEND_STATUS CacheBufferToQueue(const char* buffer, std::size_t bufferLen) noexcept;
        runtime::SEND_STATUS CacheAndRegister(const char* buffer, const std::size_t bufferLen) noexcept;
        CSendingMessageQueueItem* MallocSendingMessageQueueItem(std::size_t size) noexcept;
        inline void FreeSendingMessageQueueItem(CSendingMessageQueueItem* sendingMessageQueueItem) noexcept;
        SEND_STATUS SendIoMsg(const char* buffer, std::size_t bufferLen) noexcept;

        bool m_needClose;
        std::size_t m_highWaterMark;   // Maximum queue size in bytes (configurable)
        std::size_t m_lowWaterMark;    // Low-watermark threshold for notification (0 = disabled)
        std::size_t m_lowWaterMarkNextBytes; // Next threshold for low-watermark notify
        std::size_t m_queueBytes;      // Current total bytes in sending queue
        SizeUnboundQueue<CSendingMessageQueueItem> m_sendingMessageQueue;
        static constexpr std::size_t K_MAX_BATCH_IOV =
#if defined(IOV_MAX)
            (IOV_MAX < 64 ? static_cast<std::size_t>(IOV_MAX) : 64)
#else
            16
#endif
            ;
        struct iovec m_batchIov[K_MAX_BATCH_IOV];
    };
} // namespace runtime

#include "common/ifl_io_handler.inl"
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif
