// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/log.h"

template <typename SERVICE_TYPE>
runtime::CIflChannelClientServiceHandler<SERVICE_TYPE>::CIflChannelClientServiceHandler(
    SERVICE_TYPE& rService,
    runtime::socket::handle_type handle,
    const std::uint32_t handleID,
    const runtime::IpAddress& rRemoteAddr,
    const runtime::IpAddress& localAddr,
    const PROT_TYPE protType) noexcept
    : CIflChannelClientServiceHandlerBase<SERVICE_TYPE, CIflChannelClientServiceHandler<SERVICE_TYPE>>(rRemoteAddr, localAddr, protType, handleID, rService, this, handle)
{
}

namespace
{
} // namespace

template <typename SERVICE_TYPE, template <typename SERVICE_TYPE_PARAM> class SERVICE_HANDLER>
std::int32_t runtime::CreateIflClientServiceHandler(
    SERVICE_HANDLER<SERVICE_TYPE>*& handler,
    SERVICE_TYPE& rService,
    runtime::socket::handle_type handle,
    const std::uint32_t handleID,
    const runtime::IpAddress& rRemoteAddr,
    const runtime::IpAddress& localAddr,
    const PROT_TYPE protType,
    std::size_t msgBufSize) noexcept
{
    if (handle == RUNTIME_CORE_INVALID_HANDLE || msgBufSize == 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("CreateIflClientServiceHandler() failed: invalid parameters.");
        return -1;
    }

    handler = RUNTIME_CORE_NEW(SERVICE_HANDLER<SERVICE_TYPE>, rService, handle, handleID, rRemoteAddr, localAddr, protType);
    if (!handler)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("CreateIflClientServiceHandler() failed: new SERVICE_HANDLER allocation failed.");
        return -1;
    }

    std::int32_t ret = handler->Init(msgBufSize);
    if (ret != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("CreateIflClientServiceHandler() failed: handler init failed with code {}.", ret);
        RUNTIME_CORE_DELETE(handler);
        handler = nullptr;
        return ret;
    }

    ret = handler->RegisterHandler(runtime::socket::kReadMask);
    if (ret != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("CreateIflClientServiceHandler() failed: RegisterHandler() failed (ret={}, handle={})",
                          ret, handle);
        RUNTIME_CORE_DELETE(handler);
        handler = nullptr;
        return ret;
    }

    return 0;
}

template <typename SERVICE_TYPE, template <typename SERVICE_TYPE_PARAM> class SERVICE_HANDLER>
std::int32_t runtime::CreateIflClientServiceHandler(
    SERVICE_HANDLER<SERVICE_TYPE>*& handler,
    SERVICE_TYPE& rService,
    runtime::socket::handle_type handle,
    const std::uint32_t handleID,
    const runtime::IpAddress& rRemoteAddr,
    const runtime::IpAddress& localAddr,
    const PROT_TYPE protType,
    const std::size_t msgBufSize,
    const std::size_t sendQueueHighWaterMarkBytes) noexcept
{
    const std::int32_t rc = runtime::CreateIflClientServiceHandler(handler, rService, handle, handleID, rRemoteAddr, localAddr, protType, msgBufSize);
    if (rc != 0 || !handler)
    {
        return rc;
    }

    if (sendQueueHighWaterMarkBytes > 0)
    {
        handler->setSendQueueHighWaterMarkBytes(sendQueueHighWaterMarkBytes);
    }

    return 0;
}
