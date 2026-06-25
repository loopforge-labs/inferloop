// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/log.h"

template <typename SERVICE_TYPE>
runtime::CIflChannelServerServiceHandler<SERVICE_TYPE>::CIflChannelServerServiceHandler(
    SERVICE_TYPE& rService,
    runtime::socket::handle_type handle,
    const std::uint32_t handleID) noexcept
    : CIflChannelServerServiceHandlerBase<SERVICE_TYPE, CIflChannelServerServiceHandler<SERVICE_TYPE>>(handleID, rService, this, handle)
{
}

template <typename SERVICE_TYPE, template <typename...> typename SERVICE_HANDLER>
std::int32_t runtime::CreateAndRegisterIflServerHandler(
    SERVICE_HANDLER<SERVICE_TYPE>*& handler,
    SERVICE_TYPE& rService,
    runtime::socket::handle_type handle,
    std::uint32_t handleID,
    const std::uint32_t msgBufSize) noexcept
{
    handler = RUNTIME_CORE_NEW(SERVICE_HANDLER<SERVICE_TYPE>, rService, handle, handleID);
    if (!handler)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("CreateAndRegisterIflServerHandler() failed: handler allocation failed.");
        return -1;
    }

    std::int32_t ret = handler->Init(msgBufSize);
    if (ret != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("CreateAndRegisterIflServerHandler() failed: Init() failed (ret={}, handle={}, bufSize={})",
                          ret, handle, msgBufSize);
        RUNTIME_CORE_DELETE(handler);
        handler = nullptr;
        return ret;
    }

    ret = handler->RegisterHandler(runtime::socket::kReadMask);
    if (ret != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("CreateAndRegisterIflServerHandler() failed: RegisterHandler() failed (ret={}, handle={})",
                          ret, handle);
        RUNTIME_CORE_DELETE(handler);
        handler = nullptr;
        return ret;
    }

    return 0;
}

template <typename SERVICE_TYPE, template <typename...> typename SERVICE_HANDLER>
std::int32_t runtime::CreateAndRegisterIflServerHandler(
    SERVICE_HANDLER<SERVICE_TYPE>*& handler,
    SERVICE_TYPE& rService,
    runtime::socket::handle_type handle,
    std::uint32_t handleID,
    const std::uint32_t msgBufSize,
    const std::size_t sendQueueHighWaterMarkBytes) noexcept
{
    const std::int32_t rc = runtime::CreateAndRegisterIflServerHandler(handler, rService, handle, handleID, msgBufSize);
    if (RUNTIME_CORE_UNLIKELY(rc != 0 || handler == nullptr))
    {
        return rc;
    }

    if (sendQueueHighWaterMarkBytes > 0)
    {
        handler->setSendQueueHighWaterMarkBytes(sendQueueHighWaterMarkBytes);
    }

    return 0;
}
