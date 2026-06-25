// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

/**
 * @file channel_async_acceptor.h
 * @brief channel async acceptor (reactor-embedded)
 *
 * @details
 *  - No dedicated acceptor thread.
 *  - Uses reactor-embedded TCP acceptor handlers.
 *  - The trimmed open-source tree retains TCP only.
 */
#pragma once


#include "runtime_core/comm_def.h"
#include "runtime_core/connection/acceptor/protocol_acceptor_base.h"
#include "runtime_core/protocol/channel/channel_tcp_acceptor.h"

namespace runtime
{
    template <typename SERVICE_TYPE>
    class ChannelAsyncAcceptor final
    {
    public:
        explicit ChannelAsyncAcceptor(SERVICE_TYPE& service) noexcept;

        ~ChannelAsyncAcceptor() noexcept;

        [[nodiscard]] std::int32_t Open(const RuntimeString& ipAddr,
                                        std::uint16_t portNo,
                                        const PROT_TYPE protType) noexcept;

        void Close() noexcept;

        [[nodiscard]] runtime::socket::handle_type getHandle() const noexcept;
        [[nodiscard]] runtime::socket::SocketView getSocketView() const noexcept;

        [[nodiscard]] std::int32_t RegisterInterest(runtime::socket::react_mask_t mask) noexcept;

        [[nodiscard]] std::int32_t UnregisterInterest(runtime::socket::react_mask_t mask) noexcept;

    private:
        SERVICE_TYPE& m_service;
        ProtocolAcceptorBase* m_acceptor{nullptr};
    };
} // namespace runtime

#include "runtime_core/protocol/channel/channel_async_acceptor.inl"
