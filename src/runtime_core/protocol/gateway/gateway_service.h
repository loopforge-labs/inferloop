// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/protocol/channel/channel_client_service.h"
#include "runtime_core/protocol/channel/channel_client_server_service.h"

namespace runtime
{
    template <typename GATEWAY_SERVICE_TYPE>
    class GatewayService : public GATEWAY_SERVICE_TYPE
    {
        template <typename GATEWAY_MSG_TYPE>
        class GatewayMsgEncoder
        {
        public:
            /**
             * @brief Encodes message into buffer
             * @param msgBuf [in,out] Buffer pointer (may be nullptr when probing)
             * @param msgBufLen [in]  Buffer capacity in bytes
             * @param rChannelMsg [in] Message to encode
             * @return Required size in bytes. If > msgBufLen, caller must resize and retry.
             */
            static std::size_t EncodeMsg(char* msgBuf, std::size_t msgBufLen, GATEWAY_MSG_TYPE& rChannelMsg) noexcept;
        };

        static constexpr std::uint32_t kInitMsgBufLen = 64;

    public:
        std::int32_t OnInit() noexcept override;
        std::int32_t OnExit() noexcept override;

    protected:
        // template <typename GATEWAY_MSG_TYPE>
        // runtime::SEND_STATUS SendGatewayMsg(std::uint32_t& handleID, GATEWAY_MSG_TYPE& rChannelMsg, IpAddress& rRemoteAddr, IpAddress* localAddr = nullptr);

        // template <typename GATEWAY_MSG_TYPE>
        // runtime::SEND_STATUS SendGatewayMsg(GATEWAY_MSG_TYPE& rChannelMsg, IpAddress& rRemoteAddr, IpAddress* localAddr = nullptr);

        // Add [[nodiscard]] to enforce return value checking
        template <typename GATEWAY_MSG_TYPE, typename HANDLER_TYPE>
        [[nodiscard]] SEND_STATUS SendGatewayMsg(GATEWAY_MSG_TYPE& msg, HANDLER_TYPE* handler);

        // template <typename GATEWAY_MSG_TYPE, typename HANDLER_TYPE>
        // runtime::SEND_STATUS SendGatewayMsg(GATEWAY_MSG_TYPE& msg, const std::uint32_t handleID);

        // template <typename GATEWAY_MSG_TYPE>
        // runtime::SEND_STATUS SendGatewayMsg_n(GATEWAY_MSG_TYPE& rChannelMsg, ChannelHandler* handler);

        // template <typename GATEWAY_MSG_TYPE>
        // runtime::SEND_STATUS SendGatewayMsg_n(GATEWAY_MSG_TYPE& rChannelMsg, const std::uint32_t handleID);
    };

    using GatewayClientService = GatewayService<ChannelClientService>;
    using GatewayClientServerService = GatewayService<ChannelClientServerService>;
} // namespace runtime

#include "runtime_core/protocol/gateway/gateway_service.inl"
