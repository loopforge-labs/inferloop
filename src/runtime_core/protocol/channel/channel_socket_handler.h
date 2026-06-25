// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

namespace runtime
{
    // SERVICE_TYPE is retained to keep the handler template surface stable.
    /**
     * @brief channel Synchronous I/O Handler.
     * @tparam SERVICE_TYPE The service type this handler is associated with.
     * @tparam REACTOR_HANDLER The base reactor handler type.
     */
    template <typename SERVICE_TYPE, typename REACTOR_HANDLER>
    class ChannelSocketHandler : public REACTOR_HANDLER
    {
    public:
        /**
         * @brief Constructs a channel socket handler.
         * @param handleID Unique identifier for this handler.
         * @param args Arguments to be forwarded to the REACTOR_HANDLER constructor.
         */
        template <typename... Args>
        ChannelSocketHandler(std::uint32_t handleID, Args&&... args) noexcept;
        ~ChannelSocketHandler() noexcept override = default;

        /**
         * @brief Gets the unique handle ID of this handler.
         * @return The handle ID.
         */
        inline std::uint32_t getHandleID() const noexcept;

    private:
        const std::uint32_t m_handleID; // Stores the unique handle ID.
    };
} // namespace runtime
#include "runtime_core/protocol/channel/channel_socket_handler.inl"
