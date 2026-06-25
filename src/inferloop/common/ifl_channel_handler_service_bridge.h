// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"
#include "runtime_core/protocol/channel/channel_client_handler.h"
#include "runtime_core/protocol/channel/channel_server_handler.h"
#include "common/ifl_io_handler.h"
#include "runtime_core/reactor/socket_reactor_handler.h"

namespace runtime
{
    template <typename SERVICE_TYPE, typename SERVICE_HANDLER>
    class CIflChannelHandlerServiceBridge : public SERVICE_TYPE::ServiceHandler
    {
    public:
        template <typename... Args>
        CIflChannelHandlerServiceBridge(SERVICE_TYPE& service, SERVICE_HANDLER* handler, Args&&... args) noexcept;

        ~CIflChannelHandlerServiceBridge() override = default;

    public:
        // These must be public for SFINAE-based callback dispatch from CIflIoHandler
        void OnSendComplete() noexcept;
        void OnSendQueueLowWatermark(std::size_t queueBytes) noexcept;
        void OnSendQueueEmpty() noexcept;

    protected:
        using bridge_t = CIflChannelHandlerServiceBridge<SERVICE_TYPE, SERVICE_HANDLER>;

        inline SERVICE_HANDLER* getSelf() noexcept
        {
            return static_cast<SERVICE_HANDLER*>(this);
        }

        inline const SERVICE_HANDLER* getSelf() const noexcept
        {
            return static_cast<const SERVICE_HANDLER*>(this);
        }

        SERVICE_TYPE& getService() noexcept;

        runtime::SMessageParseResult OnParseMessage(char* buffer, const std::size_t bufferLen) noexcept;

        inline void HandleException() noexcept override;

    private:
        SERVICE_TYPE& m_service;
    };

    template <typename SERVICE_TYPE, typename SERVICE_HANDLER>
    using CIflChannelServerServiceHandlerBase =
        runtime::ChannelServerHandler<SERVICE_TYPE,
            runtime::CIflIoHandler<runtime::SocketReactorHandler<runtime::CIflChannelHandlerServiceBridge<SERVICE_TYPE,
                SERVICE_HANDLER>>>>;

    template <typename SERVICE_TYPE, typename SERVICE_HANDLER>
    using CIflChannelClientServiceHandlerBase =
        runtime::ChannelClientHandler<SERVICE_TYPE,
            runtime::CIflIoHandler<runtime::SocketReactorHandler<runtime::CIflChannelHandlerServiceBridge<SERVICE_TYPE,
                SERVICE_HANDLER>>>>;
} // namespace runtime

#include "common/ifl_channel_handler_service_bridge.inl"
