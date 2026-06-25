// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/os/os_socket.h"

#include "runtime_core/log.h"
#include "runtime_core/os/os_last_error.h"

namespace
{
    // Prefer minimal SFINAE to detect and call Handler::OnSendComplete() if it exists
    template <typename T>
    inline auto TryCallOnSendComplete(T& handler, int) -> decltype(handler.OnSendComplete(), void())
    {
        handler.OnSendComplete();
    }

    template <typename T>
    inline void TryCallOnSendComplete(T&, ...)
    {
        // Fallback when OnSendComplete() is not available on T
    }

    template <typename T>
    inline auto TryCallOnSendQueueLowWatermark(T& handler, std::size_t queueBytes, int)
        -> decltype(handler.OnSendQueueLowWatermark(queueBytes), void())
    {
        handler.OnSendQueueLowWatermark(queueBytes);
    }

    template <typename T>
    inline void TryCallOnSendQueueLowWatermark(T&, std::size_t, ...)
    {
        // Fallback when OnSendQueueLowWatermark() is not available on T
    }

    template <typename T>
    inline auto TryCallOnSendQueueEmpty(T& handler, int) -> decltype(handler.OnSendQueueEmpty(), void())
    {
        handler.OnSendQueueEmpty();
    }

    template <typename T>
    inline void TryCallOnSendQueueEmpty(T&, ...)
    {
        // Fallback when OnSendQueueEmpty() is not available on T
    }
} // namespace

template <typename REACTOR_HANDLER>
runtime::CIflIoHandler<REACTOR_HANDLER>::CSendingMessageQueueItem::CSendingMessageQueueItem(const std::size_t size) noexcept
    : m_size(size)
    , m_offset(0)
{
    RUNTIME_CORE_ASSERT(m_size > 0);
    RUNTIME_CORE_ASSERT(m_size > m_offset);
}

template <typename REACTOR_HANDLER>
runtime::CIflIoHandler<REACTOR_HANDLER>::CSendingMessageQueueItem::CSendingMessageQueueItem(const std::size_t size, const std::size_t offset) noexcept
    : m_size(size)
    , m_offset(offset)
{
    RUNTIME_CORE_ASSERT(m_size > 0);
    RUNTIME_CORE_ASSERT(m_size > m_offset);
}

template <typename REACTOR_HANDLER>
inline std::size_t runtime::CIflIoHandler<REACTOR_HANDLER>::CSendingMessageQueueItem::getSize() const noexcept
{
    return m_size - m_offset;
}

template <typename REACTOR_HANDLER>
inline char* runtime::CIflIoHandler<REACTOR_HANDLER>::CSendingMessageQueueItem::getBuffer() noexcept
{
    return this->getOriBuffer() + m_offset;
}

template <typename REACTOR_HANDLER>
inline std::size_t runtime::CIflIoHandler<REACTOR_HANDLER>::CSendingMessageQueueItem::getOriSize() const noexcept
{
    return m_size;
}

template <typename REACTOR_HANDLER>
inline char* runtime::CIflIoHandler<REACTOR_HANDLER>::CSendingMessageQueueItem::getOriBuffer() noexcept
{
    return m_buffer;
}

template <typename REACTOR_HANDLER>
inline void runtime::CIflIoHandler<REACTOR_HANDLER>::CSendingMessageQueueItem::ResetOffset() noexcept
{
    m_offset = 0;
}

template <typename REACTOR_HANDLER>
inline void runtime::CIflIoHandler<REACTOR_HANDLER>::CSendingMessageQueueItem::AdvanceOffset(const std::size_t bytes) noexcept
{
    RUNTIME_CORE_ASSERT(m_offset + bytes <= m_size && "Offset overflow");
    m_offset += bytes;
}

template <typename REACTOR_HANDLER>
inline std::size_t runtime::CIflIoHandler<REACTOR_HANDLER>::CSendingMessageQueueItem::getOffset() const noexcept
{
    return m_offset;
}

template <typename REACTOR_HANDLER>
template <typename... Args>
runtime::CIflIoHandler<REACTOR_HANDLER>::CIflIoHandler(Args&&... args) noexcept
    : IoHandlerBase<REACTOR_HANDLER>(std::forward<Args>(args)...)
    , m_needClose(false)
    , m_highWaterMark(K_HIGH_WATER_MARK_DEFAULT)
    , m_lowWaterMark(0)
    , m_lowWaterMarkNextBytes(0)
    , m_queueBytes(0)
{
}

template <typename REACTOR_HANDLER>
template <typename... Args>
runtime::CIflIoHandler<REACTOR_HANDLER>::CIflIoHandler(std::size_t highWaterMark, Args&&... args) noexcept
    : IoHandlerBase<REACTOR_HANDLER>(std::forward<Args>(args)...)
    , m_needClose(false)
    , m_highWaterMark(highWaterMark > K_HIGH_WATER_MARK_DEFAULT ? highWaterMark : K_HIGH_WATER_MARK_DEFAULT)
    , m_lowWaterMark(0)
    , m_lowWaterMarkNextBytes(0)
    , m_queueBytes(0)
{
}

template <typename REACTOR_HANDLER>
void runtime::CIflIoHandler<REACTOR_HANDLER>::setSendQueueHighWaterMarkBytes(std::size_t bytes) noexcept
{
    if (bytes < K_HIGH_WATER_MARK_DEFAULT)
    {
        bytes = K_HIGH_WATER_MARK_DEFAULT;
    }
    m_highWaterMark = bytes;
    if (m_lowWaterMark > m_highWaterMark)
    {
        m_lowWaterMark = m_highWaterMark;
    }
}

template <typename REACTOR_HANDLER>
void runtime::CIflIoHandler<REACTOR_HANDLER>::setSendQueueLowWaterMarkBytes(std::size_t bytes) noexcept
{
    if (bytes == 0)
    {
        m_lowWaterMark = 0;
        m_lowWaterMarkNextBytes = 0;
        return;
    }
    if (bytes > m_highWaterMark)
    {
        bytes = m_highWaterMark;
    }
    m_lowWaterMark = bytes;
    m_lowWaterMarkNextBytes = 0;
}

template <typename REACTOR_HANDLER>
runtime::CIflIoHandler<REACTOR_HANDLER>::~CIflIoHandler() noexcept
{
    FreeCache();
}

template <typename REACTOR_HANDLER>
void runtime::CIflIoHandler<REACTOR_HANDLER>::FreeCache() noexcept
{
    CSendingMessageQueueItem* item = m_sendingMessageQueue.PopFront();

    while (item)
    {
        RUNTIME_CORE_ASSERT(item->getBuffer());

        m_queueBytes -= item->getOriSize();
        this->FreeSendingMessageQueueItem(item);
        item = m_sendingMessageQueue.PopFront();
    }
    
    RUNTIME_CORE_ASSERT(m_queueBytes == 0);
    m_queueBytes = 0;
}

/**
 * @brief Handles socket readable events from the reactor
 */
template <typename REACTOR_HANDLER>
void runtime::CIflIoHandler<REACTOR_HANDLER>::HandleInput() noexcept
{
    runtime::socket::s_size_t bits = REACTOR_HANDLER::ReadMsg(this->getCurBuf(), this->getCurBufLen());

    if (RUNTIME_CORE_LIKELY(bits > 0))
    {
        const auto procResult = this->ProcMsg(static_cast<std::int32_t>(bits));
        
        if (RUNTIME_CORE_UNLIKELY(procResult == runtime::PROC_MSG_RESULT::kObjectDeleted))
        {
            return;
        }
        
        if (RUNTIME_CORE_UNLIKELY((procResult != runtime::PROC_MSG_RESULT::kSuccess) && (procResult != runtime::PROC_MSG_RESULT::kNeedMoreData)))  
        {
            this->HandleException();
        }
    }
    else if (bits == runtime::socket::NET_IO_WOULD_BLOCK)
    {
        // No data
    }
    else
    {
        this->HandleException();
    }
}

/**
 * @brief Handles socket writable events from the reactor
 */
template <typename REACTOR_HANDLER>
void runtime::CIflIoHandler<REACTOR_HANDLER>::HandleOutput() noexcept
{
    CSendingMessageQueueItem* sendingMessageQueueItem = m_sendingMessageQueue.Front();
    const std::size_t prevQueueBytes = m_queueBytes;

    while (sendingMessageQueueItem)
    {
        const auto res = this->SendQueueBatch();

        if (RUNTIME_CORE_LIKELY(SEND_STATUS::kSucceed == res))
        {
            sendingMessageQueueItem = m_sendingMessageQueue.Front();
            continue;
        }
        else if (SEND_STATUS::kWaiting == res)
        {
            return;
        }
        else
        {
            RUNTIME_CORE_ASSERT(SEND_STATUS::kFailed == res);
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to send message, connection might be closed");

            this->getService().UnregisterHandler(this, runtime::socket::kWriteMask);
            OnNetworkErrorProc();
            return;
        }
    }

    if (m_needClose)
    {
        CloseDirect();
        RUNTIME_CORE_DELETE(this);
    }
    else
    {
        CheckLowWatermark(prevQueueBytes);
        if (prevQueueBytes > 0 && m_queueBytes == 0)
        {
            TryCallOnSendQueueEmpty(static_cast<REACTOR_HANDLER&>(*this), 0);
        }
        this->getService().UnregisterHandler(this, runtime::socket::kWriteMask);
        TryCallOnSendComplete(static_cast<REACTOR_HANDLER&>(*this), 0);
    }
}

/**
 * @brief Main entry point for message sending
 */
template <typename REACTOR_HANDLER>
runtime::SEND_STATUS runtime::CIflIoHandler<REACTOR_HANDLER>::SendHandlerMessage(const char* buffer, const std::size_t bufferLen) noexcept
{
    RUNTIME_CORE_ASSERT(buffer);
    RUNTIME_CORE_ASSERT(bufferLen > 0);

    if (RUNTIME_CORE_UNLIKELY(buffer == nullptr || bufferLen == 0))
    {
        RUNTIME_CORE_RUN_WARNING_LOG("Invalid parameters: buffer={}, length={}",
                            static_cast<const void*>(buffer), bufferLen);
        return SEND_STATUS::kFailed;
    }

    if (RUNTIME_CORE_UNLIKELY(m_queueBytes + bufferLen > m_highWaterMark))
    {
        RUNTIME_CORE_RUN_DEBUG_LOG("Send queue high water mark reached: {} + {} > {} bytes",
                            m_queueBytes, bufferLen, m_highWaterMark);
        return SEND_STATUS::kFull;
    }

    if (this->getHandle() != RUNTIME_CORE_INVALID_HANDLE && m_sendingMessageQueue.isEmpty())
    {
        return this->SendIoMsg(buffer, bufferLen);
    }

    return CacheBufferToQueue(buffer, bufferLen);
}

template <typename REACTOR_HANDLER>
runtime::SEND_STATUS runtime::CIflIoHandler<REACTOR_HANDLER>::SendMessageImpl(CSendingMessageQueueItem* item) noexcept
{
    RUNTIME_CORE_ASSERT(item != nullptr);
    RUNTIME_CORE_ASSERT(item->getSize() > 0);

    if (RUNTIME_CORE_UNLIKELY(item == nullptr))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("SendMessageImpl called with null item");
        return SEND_STATUS::kFailed;
    }

    const runtime::socket::s_size_t byte = this->SendMsg(item->getBuffer(), item->getSize());

    if (RUNTIME_CORE_LIKELY(byte > 0))
    {
        if (item->getSize() > static_cast<std::size_t>(byte))
        {
            item->AdvanceOffset(static_cast<std::size_t>(byte));
            return SEND_STATUS::kWaiting;
        }
        return SEND_STATUS::kSucceed;
    }

    if (byte == runtime::socket::NET_IO_WOULD_BLOCK)
    {
        return SEND_STATUS::kWaiting;
    }

    return SEND_STATUS::kFailed;
}

template <typename REACTOR_HANDLER>
runtime::socket::s_size_t runtime::CIflIoHandler<REACTOR_HANDLER>::SendMsgV(const struct iovec* iov, const std::size_t iovcnt) noexcept
{
    if (iov == nullptr || iovcnt == 0)
    {
        return runtime::socket::NET_IO_ERROR;
    }

    constexpr int MAX_EINTR_RETRIES = 5;
    int retry_count = 0;

    while (retry_count < MAX_EINTR_RETRIES)
    {
        const auto byte = ::writev(this->getHandle(), iov, static_cast<int>(iovcnt));
        if (byte >= 0)
        {
            return byte;
        }

        if (errno == EINTR)
        {
            ++retry_count;
            continue;
        }
        if (errno == EAGAIN)
        {
            return runtime::socket::NET_IO_WOULD_BLOCK;
        }
        return runtime::socket::NET_IO_ERROR;
    }

    return runtime::socket::NET_IO_ERROR;
}

template <typename REACTOR_HANDLER>
std::size_t runtime::CIflIoHandler<REACTOR_HANDLER>::FillIovecs(struct iovec* out_iov, const std::size_t max_iov, std::size_t& out_bytes) noexcept
{
    out_bytes = 0;
    if (out_iov == nullptr || max_iov == 0)
    {
        return 0;
    }

    std::size_t n = 0;
    auto* item = m_sendingMessageQueue.Front();
    while (item && n < max_iov)
    {
        const std::size_t len = item->getSize();
        if (len > 0)
        {
            out_iov[n].iov_base = item->getBuffer();
            out_iov[n].iov_len = len;
            out_bytes += len;
            ++n;
        }
        item = m_sendingMessageQueue.Next(item);
    }

    return n;
}

template <typename REACTOR_HANDLER>
void runtime::CIflIoHandler<REACTOR_HANDLER>::ConsumeQueueBytes(std::size_t bytes) noexcept
{
    const std::size_t prevQueueBytes = m_queueBytes;
    while (bytes > 0)
    {
        auto* item = m_sendingMessageQueue.Front();
        if (!item)
        {
            break;
        }

        const std::size_t remain = item->getSize();
        if (remain == 0)
        {
            m_queueBytes -= item->getOriSize();
            m_sendingMessageQueue.PopFront();
            this->FreeSendingMessageQueueItem(item);
            continue;
        }

        if (bytes >= remain)
        {
            bytes -= remain;
            m_queueBytes -= item->getOriSize();
            m_sendingMessageQueue.PopFront();
            this->FreeSendingMessageQueueItem(item);
        }
        else
        {
            item->AdvanceOffset(bytes);
            bytes = 0;
        }
    }

    CheckLowWatermark(prevQueueBytes);
}

template <typename REACTOR_HANDLER>
runtime::SEND_STATUS runtime::CIflIoHandler<REACTOR_HANDLER>::SendQueueBatch() noexcept
{
    std::size_t batchBytes = 0;
    const std::size_t iovcnt = FillIovecs(m_batchIov, K_MAX_BATCH_IOV, batchBytes);
    if (iovcnt == 0)
    {
        return SEND_STATUS::kSucceed;
    }

    const auto sent = SendMsgV(m_batchIov, iovcnt);
    if (sent > 0)
    {
        ConsumeQueueBytes(static_cast<std::size_t>(sent));
        if (static_cast<std::size_t>(sent) < batchBytes)
        {
            return SEND_STATUS::kWaiting;
        }
        return SEND_STATUS::kSucceed;
    }
    if (sent == runtime::socket::NET_IO_WOULD_BLOCK)
    {
        return SEND_STATUS::kWaiting;
    }
    return SEND_STATUS::kFailed;
}

template <typename REACTOR_HANDLER>
runtime::SEND_STATUS runtime::CIflIoHandler<REACTOR_HANDLER>::CacheBufferToQueue(const char* buffer, const std::size_t bufferLen) noexcept
{
    CSendingMessageQueueItem* item = this->MallocSendingMessageQueueItem(bufferLen);
    if (RUNTIME_CORE_LIKELY(item))
    {
        std::memcpy(item->getOriBuffer(), buffer, bufferLen);
        m_sendingMessageQueue.PushBack(item);
        m_queueBytes += bufferLen;

        return SEND_STATUS::kPushed;
    }

    return SEND_STATUS::kFailed;
}

template <typename REACTOR_HANDLER>
inline std::int32_t runtime::CIflIoHandler<REACTOR_HANDLER>::RegisterHandler(const runtime::socket::react_mask_t mask) noexcept
{
    return this->getService().RegisterHandler(this, mask);
}

template <typename REACTOR_HANDLER>
inline std::int32_t runtime::CIflIoHandler<REACTOR_HANDLER>::UnregisterHandler(const runtime::socket::react_mask_t mask) noexcept
{
    return this->getService().UnregisterHandler(this, mask);
}

template <typename REACTOR_HANDLER>
inline std::uint32_t runtime::CIflIoHandler<REACTOR_HANDLER>::getCachedMessageNum() noexcept
{
    return m_sendingMessageQueue.Size();
}

template <typename REACTOR_HANDLER>
inline void runtime::CIflIoHandler<REACTOR_HANDLER>::OnNetworkErrorProc() noexcept
{
    FreeCache();
    this->HandleException();
}

template <typename REACTOR_HANDLER>
inline void runtime::CIflIoHandler<REACTOR_HANDLER>::CheckLowWatermark(const std::size_t prevBytes) noexcept
{
    if (m_needClose || m_lowWaterMark == 0)
    {
        return;
    }
    if (m_queueBytes > m_lowWaterMark)
    {
        m_lowWaterMarkNextBytes = 0;
        return;
    }
    if (m_lowWaterMarkNextBytes == 0)
    {
        m_lowWaterMarkNextBytes = m_lowWaterMark;
    }
    if (m_queueBytes <= m_lowWaterMarkNextBytes && prevBytes > m_queueBytes)
    {
        TryCallOnSendQueueLowWatermark(static_cast<REACTOR_HANDLER&>(*this), m_queueBytes, 0);
        m_lowWaterMarkNextBytes = m_queueBytes / 2;
        if (m_lowWaterMarkNextBytes == 0 && m_queueBytes > 0)
        {
            m_lowWaterMarkNextBytes = 1;
        }
    }
}

template <typename REACTOR_HANDLER>
typename runtime::CIflIoHandler<REACTOR_HANDLER>::CSendingMessageQueueItem* runtime::CIflIoHandler<REACTOR_HANDLER>::MallocSendingMessageQueueItem(const std::size_t size) noexcept
{
    void* p = this->getService().Malloc(size + sizeof(CSendingMessageQueueItem));
    if (RUNTIME_CORE_LIKELY(p))
    {
        return new (p) CSendingMessageQueueItem(size);
    }

    RUNTIME_CORE_SYS_ERROR_LOG("Memory allocation failed");

    return nullptr;
}

template <typename REACTOR_HANDLER>
inline void runtime::CIflIoHandler<REACTOR_HANDLER>::FreeSendingMessageQueueItem(CSendingMessageQueueItem* sendingMessageQueueItem) noexcept
{
    this->getService().Free(sendingMessageQueueItem, sendingMessageQueueItem->getOriSize() + sizeof(CSendingMessageQueueItem));
}

template <typename REACTOR_HANDLER>
runtime::SEND_STATUS runtime::CIflIoHandler<REACTOR_HANDLER>::CacheAndRegister(const char* buffer, const std::size_t bufferLen) noexcept
{
    RUNTIME_CORE_ASSERT(buffer != nullptr);
    RUNTIME_CORE_ASSERT(bufferLen > 0);
    RUNTIME_CORE_ASSERT(m_sendingMessageQueue.isEmpty());

    if (RUNTIME_CORE_UNLIKELY(buffer == nullptr || bufferLen == 0))
    {
        return SEND_STATUS::kFailed;
    }

    CSendingMessageQueueItem* item = this->MallocSendingMessageQueueItem(bufferLen);
    if (RUNTIME_CORE_UNLIKELY(!item))
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Memory allocation failed");
        return SEND_STATUS::kFailed;
    }

    std::memcpy(item->getOriBuffer(), buffer, bufferLen);

    m_sendingMessageQueue.PushBack(item);
    m_queueBytes += bufferLen;

    if (RUNTIME_CORE_UNLIKELY(this->RegisterHandler(runtime::socket::kWriteMask) != 0))
    {
        auto* back = m_sendingMessageQueue.Back();
        if (back == item)
        {
            if (m_sendingMessageQueue.PopBack())
            {
                m_queueBytes -= bufferLen;
                FreeSendingMessageQueueItem(item);
            }
            else
            {
                RUNTIME_CORE_SYS_ERROR_LOG("Inconsistent state: failed to pop from sending queue");
            }
        }
        else
        {
            m_queueBytes -= bufferLen;
            FreeSendingMessageQueueItem(item);
        }

        RUNTIME_CORE_SYS_ERROR_LOG("Failed to register handler for write events");
        return SEND_STATUS::kFailed;
    }

    return SEND_STATUS::kPushed;
}

template <typename REACTOR_HANDLER>
runtime::SEND_STATUS runtime::CIflIoHandler<REACTOR_HANDLER>::SendIoMsg(const char* buffer, const std::size_t bufferLen) noexcept
{
    RUNTIME_CORE_ASSERT(buffer && bufferLen > 0);
    RUNTIME_CORE_ASSERT(this->getHandle() != RUNTIME_CORE_INVALID_HANDLE);

    const runtime::socket::s_size_t sent = this->SendMsg(buffer, bufferLen);

    if (RUNTIME_CORE_LIKELY(sent == static_cast<runtime::socket::s_size_t>(bufferLen)))
    {
        return SEND_STATUS::kSucceed;
    }
    else if (sent > 0)
    {
        return CacheAndRegister(buffer + static_cast<std::size_t>(sent), bufferLen - static_cast<std::size_t>(sent));
    }
    else if (sent == runtime::socket::NET_IO_WOULD_BLOCK)
    {
        return CacheAndRegister(buffer, bufferLen);
    }
    else
    {
        if (sent == 0)
        {
            RUNTIME_CORE_SYS_INFO_LOG("Connection closed by peer");
        }
        else
        {
            RUNTIME_CORE_SYS_ERROR_LOG("Network error");
        }
        return SEND_STATUS::kFailed;
    }
}

template <typename REACTOR_HANDLER>
inline void runtime::CIflIoHandler<REACTOR_HANDLER>::CloseDirect() noexcept
{
    this->getService().UnregisterHandler(this, runtime::socket::kAllEventsMask);

    if (this->getHandle() != RUNTIME_CORE_INVALID_HANDLE)
    {
        runtime::socket::CloseSocket(this->getHandle(), runtime::socket::CloseMode::Graceful);
        this->setHandle(RUNTIME_CORE_INVALID_HANDLE);
    }
}

template <typename REACTOR_HANDLER>
bool runtime::CIflIoHandler<REACTOR_HANDLER>::Close() noexcept
{
    if (m_needClose)
    {
        RUNTIME_CORE_RUN_DEBUG_LOG("Handler already marked for closure");
        return true;
    }

    if (m_sendingMessageQueue.isEmpty() || !runtime::socket::isSocketValid(this->getHandle()))
    {
        CloseDirect();
        return false;
    }

    m_needClose = true;
    this->UnregisterHandler(runtime::socket::kReadMask);
    return true;
}
