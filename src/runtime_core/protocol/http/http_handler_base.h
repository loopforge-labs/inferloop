// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once
#include <forward_list>
#include <map>
#include <deque>
#include "runtime_core/export.h"
#include <deque>
#include "runtime_core/protocol/http/http_common.h"

namespace runtime
{
    /**
     * HTTP protocol handler base class (pure protocol stack, no I/O).
     * - No socket/handle ownership
     * - No reactor knowledge
     * - No read operations; subclasses feed bytes via ProcessReceivedData()
     * - SendSdpHttpHandlerMessage keeps protocol-layer buffering; actual send is delegated
     */
    class RUNTIME_CORE_EXPORT CHttpHandlerBase
    {
    public:
        enum class SEND_MESSAGE_RESULT
        {
            SEND_MESSAGE_SUCCEED = 0,
            SEND_MESSAGE_FAILED = -1,
            SEND_MESSAGE_WAITING = 1
        };

        enum class EN_HANDLER_STATE
        {
            INIT_STATE = 1,
            PARSE_HTTP_HEAD_STATE,
            RECV_BODY_STATE,
            RECV_HALF_PACKAGE_BODY_STATE,
            RECV_CHUNKED_BODY_STATE
        };

    protected:
        static constexpr std::size_t MAX_HEAD_BUF_LEN = 1024;
        static constexpr std::size_t EXTEND_CHUNKED_SIZE = 1024;
        static constexpr std::size_t CONTENT_LENGTH_UNSPECIFIED = static_cast<std::size_t>(-1);

        class CChunk
        {
        public:
            CChunk() noexcept;

            std::size_t m_nChunkSize;
            char* m_pChunk;
            CChunk* m_pPrev;
            CChunk* m_pNext;
        };

    public:
        CHttpHandlerBase() noexcept;
        virtual ~CHttpHandlerBase() noexcept;

        [[nodiscard]] std::int32_t Init() noexcept;
        virtual void Reset() noexcept;
        virtual void ReleaseBuffer() noexcept;

        // Data feeding (I/O-less): subclasses call this after filling buffer via GetWritePtr()
        // Return value: 0=request completed, 1=need more data, -1=fatal error (OnProcError invoked)
        [[nodiscard]] std::int32_t ProcessReceivedData(std::size_t nReceivedBytes) noexcept;

        // Buffer access for external readers (SIO/AIO)
        char* GetWritePtr() noexcept;
        std::size_t GetWritableSize() const noexcept;

        bool IsChunkedModule() const noexcept;
        EN_HANDLER_STATE GetState() const noexcept;
        char* GetBuffer() const noexcept;
        std::size_t GetBufferLength() const noexcept;

        void SetKeepAlive(bool bKeepAlive) noexcept;
        bool IsKeepAlive() const noexcept;

        // Protocol-layer send API (kept as-is, except actual send is delegated)
        SEND_MESSAGE_RESULT SendSdpHttpHandlerMessage(char* pMessage, std::size_t nMessageLen) noexcept;

        // Send buffer management (for avoiding allocations in hot path)
        [[nodiscard]] std::int32_t EnsureSendBuffer(std::size_t nRequired) noexcept;
        char* GetSendBuffer() noexcept;
        std::size_t GetSendBufferSize() const noexcept;

    protected:
        // Delegated send primitive (implemented by I/O layers)
        virtual runtime::socket::s_size_t DoActualSend(const char* pData, std::size_t nLen) noexcept = 0;

        // Protocol callbacks (service/customization points)
        [[nodiscard]] virtual std::int32_t OnParseMethod(HttpBuffer& method, HttpBuffer& uri, HttpBuffer& version) noexcept;
        [[nodiscard]] virtual std::int32_t OnParseHead(HttpBuffer& rKey, HttpBuffer& rValue) noexcept;
        [[nodiscard]] virtual std::int32_t OnParseBody(char* pBuffer, std::size_t nBufferLen) noexcept;
        [[nodiscard]] virtual std::int32_t OnParseNotWholeBody(char* pBuffer, std::size_t nBufferLen) noexcept;
        [[nodiscard]] virtual std::int32_t OnContParseNotWholeBody(char* pBuffer, std::size_t nBufferLen) noexcept;
        [[nodiscard]] virtual std::int32_t OnNoBodyProc() noexcept;
        virtual void OnKeepalive() noexcept;
        virtual void OnProcError() noexcept = 0;

    private:
        // State machine entry points (protocol-only; no reads inside)
        [[nodiscard]] std::int32_t HandleParseHttpHeadState() noexcept;
        [[nodiscard]] std::int32_t HandleRecvBodyState() noexcept;
        [[nodiscard]] std::int32_t HandleRecvChunkedBodyState() noexcept;
        [[nodiscard]] std::int32_t ProcessHalfPackage() noexcept;

        // Parsing helpers (protocol-only)
        [[nodiscard]] std::int32_t ParseMethod() noexcept;
        [[nodiscard]] std::int32_t ParseHead(char* pCurBuf) noexcept;
        [[nodiscard]] std::int32_t RecvBody(char* pCurBuf) noexcept;
        [[nodiscard]] std::int32_t RecvChunkedBody(char* pCurBuf) noexcept;
        [[nodiscard]] std::int32_t CheckAndEnlargeBuffer() noexcept;
        [[nodiscard]] std::int32_t EnlargeBuffer(std::size_t nNewSize, const char* pBuf, std::size_t nBytes) noexcept;
        [[nodiscard]] static bool PushChunk(std::deque<CChunk*>& rChunkQueue, const char* pChunkData, std::size_t nChunkDataLen) noexcept;
        static void ClearChunkQueue(std::deque<CChunk*>& rChunkQueue) noexcept;
        [[nodiscard]] std::int32_t PrepareForRecvChunk(const char* pLastChunk, std::size_t nLastChunkLen, const char* pCurBuf) noexcept;

        static bool isSpace(char c) noexcept;
        static bool IsEndOfLine(const char* psz) noexcept;
        static char* SkipSpaces(char* p) noexcept;
        static bool IsBufferEnd(const char* pCurBuf) noexcept;

    protected:
        std::deque<CChunk*> m_queueChunk;

        // Receive buffer (for incoming HTTP data)
        char* m_pBuffer;
        char* m_pCurBuf;

        std::size_t m_nBytes;
        std::size_t m_nContentLength;
        std::size_t m_nAllocatedBufLen;
        EN_HANDLER_STATE m_State;
        bool m_bChunkedModule;
        bool m_bKeepAlive;

        // Send buffer (for outgoing HTTP messages, separate from receive buffer)
        char* m_pSendBuffer;
        std::size_t m_nSendBufSize;
    };
} // namespace runtime

#include "runtime_core/protocol/http/http_handler_base.inl"
