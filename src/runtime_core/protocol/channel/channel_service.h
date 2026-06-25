// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/export.h"

#include "runtime_core/allocator.h"
#include "runtime_core/protocol/channel/channel_socket_service.h"

namespace runtime
{
    using ChannelServiceBase = ChannelSocketService;

    class RUNTIME_CORE_EXPORT ChannelService : public ChannelServiceBase
    {
    public:
        ~ChannelService() noexcept override;

        // Make AllocHandleID public for coroutine connector access
        std::uint32_t AllocHandleID() noexcept;

        template <typename HANDLER_TYPE>
        static void ReleaseHandler(HANDLER_TYPE* handler) noexcept;

    private:
        std::uint32_t m_handleID = 0;
    };
} // namespace runtime
#include "runtime_core/protocol/channel/channel_service.inl"
