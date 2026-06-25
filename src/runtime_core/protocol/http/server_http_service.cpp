// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/log.h"
#include "runtime_core/protocol/http/server_http_service.h"

std::int32_t runtime::CServerHttpService::OnHttpRequestImpl(CServerHttpHandler* pServerHttpHandler) noexcept
{
    return HttpRequestProc(pServerHttpHandler, true);
}

std::int32_t runtime::CServerHttpService::OnHttpRequestNotWholeBodyImpl(CServerHttpHandler* pServerHttpHandler) noexcept
{
    return HttpRequestProc(pServerHttpHandler, false);
}

std::int32_t runtime::CServerHttpService::OnHttpRequestNoBodyImpl(CServerHttpHandler* pServerHttpHandler) noexcept
{
    return HttpNoBodyRequestProc(pServerHttpHandler);
}

std::int32_t runtime::CServerHttpService::OnContHttpRequestNotWholeBodyImpl(CServerHttpHandler* pServerHttpHandler) noexcept
{
    pServerHttpHandler->SetServiceProcessed();
    return OnHttpBodyRequest(pServerHttpHandler, false);
}

std::int32_t runtime::CServerHttpService::HttpRequestProc(CServerHttpHandler* pServerHttpHandler, const bool bHaveWholeBody) noexcept
{
    pServerHttpHandler->SetServiceProcessed();
    return OnHttpBodyRequest(pServerHttpHandler, bHaveWholeBody);
}

std::int32_t runtime::CServerHttpService::HttpNoBodyRequestProc(CServerHttpHandler* pServerHttpHandler) noexcept
{
    pServerHttpHandler->SetServiceProcessed();
    return OnHttpNoBodyRequest(pServerHttpHandler);
}

std::int32_t runtime::CServerHttpService::OnHttpBodyRequest(CServerHttpHandler*, const bool) noexcept
{
    return 0;
}

std::int32_t runtime::CServerHttpService::OnHttpNoBodyRequest(CServerHttpHandler*) noexcept
{
    RUNTIME_CORE_RUN_WARNING_LOG("There is no body in http message.");

    return 0;
}

void runtime::CServerHttpService::SendHttpResponse(CHttpRsp& rHttpRsp, const std::uint32_t nSessionID) noexcept
{
    if (CServerHttpHandler* pServerHttpHandler = GetServerHttpHandler(nSessionID))
    {
        SendHttpNestResponse(rHttpRsp, pServerHttpHandler);
    }
}