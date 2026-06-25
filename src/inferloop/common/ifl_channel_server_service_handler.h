// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

// Experimental channel server service handler (uses experimental IO handler).
#pragma once

#include "common/ifl_channel_handler_service_bridge.h"

namespace runtime
{
    template <typename SERVICE_TYPE>
    class CIflChannelServerServiceHandler final
        : public CIflChannelServerServiceHandlerBase<SERVICE_TYPE, CIflChannelServerServiceHandler<SERVICE_TYPE>>
    {
    public:
        CIflChannelServerServiceHandler(SERVICE_TYPE& rService,
                                    runtime::socket::handle_type handle,
                                    std::uint32_t handleID) noexcept;
    };

    /**
     * @brief Creates and registers a server-side service handler for an accepted connection (experimental)
     *
     * @return 0 on success, negative value on failure (caller must close handle on failure)
     */
    template <typename SERVICE_TYPE, template <typename...> typename SERVICE_HANDLER>
    [[nodiscard]] std::int32_t CreateAndRegisterIflServerHandler(
        SERVICE_HANDLER<SERVICE_TYPE>*& handler,
        SERVICE_TYPE& rService,
        runtime::socket::handle_type handle,
        std::uint32_t handleID,
        const std::uint32_t msgBufSize) noexcept;

    template <typename SERVICE_TYPE, template <typename...> typename SERVICE_HANDLER>
    [[nodiscard]] std::int32_t CreateAndRegisterIflServerHandler(
        SERVICE_HANDLER<SERVICE_TYPE>*& handler,
        SERVICE_TYPE& rService,
        runtime::socket::handle_type handle,
        std::uint32_t handleID,
        const std::uint32_t msgBufSize,
        const std::size_t sendQueueHighWaterMarkBytes) noexcept;
} // namespace runtime

#include "common/ifl_channel_server_service_handler.inl"
