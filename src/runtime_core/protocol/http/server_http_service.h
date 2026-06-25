// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/export.h"

#include "runtime_core/protocol/http/server_http_handler.h"
#include "runtime_core/protocol/http/nest_server_http_service.h"

namespace runtime
{
    class RUNTIME_CORE_EXPORT CServerHttpService : public CNestServerHttpService
    {
    public:
        std::int32_t OnHttpRequestImpl(CServerHttpHandler* pServerHttpHandler) noexcept override;
        std::int32_t OnHttpRequestNotWholeBodyImpl(CServerHttpHandler* pServerHttpHandler) noexcept override;
        std::int32_t OnContHttpRequestNotWholeBodyImpl(CServerHttpHandler* pServerHttpHandler) noexcept override;
        std::int32_t OnHttpRequestNoBodyImpl(CServerHttpHandler* pServerHttpHandler) noexcept override;

    protected:
        virtual std::int32_t OnHttpBodyRequest(CServerHttpHandler* pServerHttpHandler, bool bHaveWholeBody) noexcept;
        virtual std::int32_t OnHttpNoBodyRequest(CServerHttpHandler* pServerHttpHandler) noexcept;

        void SendHttpResponse(CHttpRsp& rHttpRsp, std::uint32_t nSessionID) noexcept;

    private:
        std::int32_t HttpRequestProc(CServerHttpHandler* pServerHttpHandler, bool bHaveWholeBody) noexcept;
        std::int32_t HttpNoBodyRequestProc(CServerHttpHandler* pServerHttpHandler) noexcept;
    };
} // namespace runtime