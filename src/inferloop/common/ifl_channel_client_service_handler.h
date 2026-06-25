// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "common/ifl_channel_handler_service_bridge.h"

namespace runtime
{
    template <typename SERVICE_TYPE>
    class CIflChannelClientServiceHandler final
        : public CIflChannelClientServiceHandlerBase<SERVICE_TYPE, CIflChannelClientServiceHandler<SERVICE_TYPE>>
    {
        using Base = CIflChannelClientServiceHandlerBase<SERVICE_TYPE, CIflChannelClientServiceHandler<SERVICE_TYPE>>;

    public:
        CIflChannelClientServiceHandler(SERVICE_TYPE& rService,
                                    runtime::socket::handle_type handle,
                                    std::uint32_t handleID,
                                    const runtime::IpAddress& rRemoteAddr,
                                    const runtime::IpAddress& localAddr,
                                    const PROT_TYPE protType) noexcept;
    };

    template <typename SERVICE_TYPE, template <typename SERVICE_TYPE_PARAM> class SERVICE_HANDLER>
    [[nodiscard]] std::int32_t CreateIflClientServiceHandler(
        SERVICE_HANDLER<SERVICE_TYPE>*& handler,
        SERVICE_TYPE& rService,
        runtime::socket::handle_type handle,
        std::uint32_t handleID,
        const runtime::IpAddress& rRemoteAddr,
        const runtime::IpAddress& localAddr,
        const PROT_TYPE protType,
        const std::size_t msgBufSize) noexcept;

    template <typename SERVICE_TYPE, template <typename SERVICE_TYPE_PARAM> class SERVICE_HANDLER>
    [[nodiscard]] std::int32_t CreateIflClientServiceHandler(
        SERVICE_HANDLER<SERVICE_TYPE>*& handler,
        SERVICE_TYPE& rService,
        runtime::socket::handle_type handle,
        std::uint32_t handleID,
        const runtime::IpAddress& rRemoteAddr,
        const runtime::IpAddress& localAddr,
        const PROT_TYPE protType,
        const std::size_t msgBufSize,
        const std::size_t sendQueueHighWaterMarkBytes) noexcept;
} // namespace runtime

#include "common/ifl_channel_client_service_handler.inl"
