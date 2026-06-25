// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once
#include "runtime_core/timer/timer_handler.h"

#include <deque>

#include "runtime_core/export.h"

#include "runtime_core/protocol/http/http_common.h"
#include "runtime_core/protocol/http/server_http_dispatcher.h"
#include "runtime_core/protocol/http/http_handler.h"

namespace runtime
{
    class RUNTIME_CORE_EXPORT CServerHttpHandler final : public CHttpHandler, public runtime::TimerHandler
    {
    public:
        CServerHttpHandler(CServerHttpDispatcher& rServerHttpDispatcher, IHandleStream* pHandleStream, std::uint16_t nPortNo) noexcept;
        ~CServerHttpHandler() noexcept override;

        void OnTimer() noexcept override;
        void HandleException() noexcept override;

        void SetSessionID(std::uint32_t nSessionID) noexcept;
        [[nodiscard]] std::uint32_t GetSessionID() const noexcept;
        [[nodiscard]] CServerHttpReq& GetServerHttpReqRef() noexcept;
        [[nodiscard]] const CServerHttpReq& GetServerHttpReqRef() const noexcept;
        [[nodiscard]] SEND_MESSAGE_RESULT SendHttpResponse(CHttpRsp& rHttpRsp) noexcept;
        void Reset() noexcept override;
        [[nodiscard]] RuntimeString& GetCharset() noexcept;
        [[nodiscard]] const RuntimeString& GetCharset() const noexcept;
        [[nodiscard]] RuntimeString& GetContentType() noexcept;
        [[nodiscard]] const RuntimeString& GetContentType() const noexcept;

        void SendHttpException(std::uint32_t nResultCode) noexcept;

        [[nodiscard]] std::uint16_t GetPortNo() const noexcept;
        void SetPortNo(std::uint16_t nPortNo) noexcept;
        [[nodiscard]] bool IsServiceProcessed() const noexcept;
        void SetServiceProcessed() noexcept;
        [[nodiscard]] bool IsHadSetKeepAliveAttribute() const noexcept;
        void SetKeepAliveAttributeFlag() noexcept;
        [[nodiscard]] bool IsKeepAliveIdle() const noexcept;
        void SetKeepAliveIdle(bool bKeepAliveIdle) noexcept;
        [[nodiscard]] IServerUrlProc* GetUrlProc() const noexcept;

        // --- SSE (Server-Sent Events) streaming support ---
        [[nodiscard]] SEND_MESSAGE_RESULT SendSseHeaders() noexcept;
        [[nodiscard]] SEND_MESSAGE_RESULT SendSseEvent(const char* pData, std::size_t nLen) noexcept;
        [[nodiscard]] SEND_MESSAGE_RESULT FinishSseStream() noexcept;

        void SetSseActive(bool bActive) noexcept;
        [[nodiscard]] bool IsSseActive() const noexcept;

        void QueueSseEvent(std::string sEvent) noexcept;
        [[nodiscard]] bool HasPendingSseEvents() const noexcept;
        [[nodiscard]] SEND_MESSAGE_RESULT DrainOneSseEvent() noexcept;

    protected:
        std::int32_t OnParseMethod(HttpBuffer& method, HttpBuffer& uri, HttpBuffer& version) noexcept override;
        std::int32_t OnParseHead(HttpBuffer& rKey, HttpBuffer& rValue) noexcept override;
        void OnProcError() noexcept override;
        void OnReadError() noexcept override;
        void OnSendError() noexcept override;
        void OnFinishSend() noexcept override;

        std::int32_t OnParseBody(char* pBuffer, std::size_t BufferLen) noexcept override;

        std::int32_t OnParseNotWholeBody(char* pBuffer, std::size_t BufferLen) noexcept override;

        std::int32_t OnContParseNotWholeBody(char* pBuffer, std::size_t nBufferLen) noexcept override;

        std::int32_t OnNoBodyProc() noexcept override;

    private:
        void ParseContentType(const char* pBuffer, std::size_t nBufferLen) noexcept;

        RuntimeString m_strContentType;
        RuntimeString m_strCharSet;

        CServerHttpReq m_ServerHttpReq;
        CServerHttpDispatcher& m_rServerHttpDispatcher;
        IServerUrlProc* m_pUrlProc;
        std::uint32_t m_nSessionID;
        std::uint16_t m_nPortNo;
        bool m_bServiceprocessed;
        bool m_bHadSetKeepAliveAttribute;
        bool m_bKeepAliveIdle;

        // SSE state
        bool m_bSseActive{false};
        bool m_bSseFinishing{false};
        std::deque<std::string> m_sseEventQueue;
    };
} // namespace runtime
#include "runtime_core/protocol/http/server_http_handler.inl"
