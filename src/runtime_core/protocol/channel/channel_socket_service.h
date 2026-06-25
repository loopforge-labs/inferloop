// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/export.h"

#include "runtime_core/reactor/service_reactor.h"
#include "runtime_core/transmit/transmit_common.h"

namespace runtime
{
    class RUNTIME_CORE_EXPORT ChannelSocketService : public ServiceReactor
    {
    public:
        ChannelSocketService() noexcept;
        ~ChannelSocketService() noexcept override;

        std::int32_t OnInit() noexcept override;
        std::int32_t OnExit() noexcept override;

    protected:
        template <typename SERVICE_TYPE, typename MESSAGE_TYPE, template <typename MESSAGE_TYPE_PARAM> class MESSAGE_ENCODER_TYPE, typename HANDLER_TYPE>
        [[nodiscard]] SEND_STATUS SendChannelMsg(MESSAGE_TYPE& rChannelMsg, HANDLER_TYPE* channelHandler) noexcept;

        template <typename SERVICE_TYPE, typename MESSAGE_TYPE, template <typename MESSAGE_TYPE_PARAM> class MESSAGE_ENCODER_TYPE, typename HANDLER_TYPE>
        [[nodiscard]] SEND_STATUS SendChannelMsg_n(MESSAGE_TYPE& rChannelMsg, HANDLER_TYPE* channelHandler) noexcept;

    public:
        char* EnsureBufferSize(std::size_t size) noexcept;

        [[nodiscard]] char* getMsgBuffer() const noexcept { return m_msgBuffer; }
        [[nodiscard]] std::uint32_t getMsgBufferLen() const noexcept { return m_msgBufferLen; }

    private:
        static constexpr std::size_t kInitMsgBufLen = 64 * 1024;

        char* m_msgBuffer;
        std::uint32_t m_msgBufferLen;
    };
} // namespace runtime
#include "runtime_core/protocol/channel/channel_socket_service.inl"
