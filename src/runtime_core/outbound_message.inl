// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/project_assert.h"

#include "runtime_core/app_manager.h"
#include "runtime_core/message_encoding/serialization_codec.h"

#include "runtime_core/log.h"

template <typename T>
std::int32_t runtime::sendMessage(T& t, const MessageAddress& rDesAddr, std::uint16_t srcType, std::uint16_t srcID) noexcept
{
    // Get runtime message from template object
    Message* message = runtime::prepareMessage(t);
    if (RUNTIME_CORE_LIKELY(message))
    {
        // Set source service information
        message->setSrcServiceType(srcType);
        message->setSrcServiceID(srcID);

        // Forward to implementation function
        return detail::sendMessageImpl(t, message, rDesAddr);
    }

    RUNTIME_CORE_RUN_ERROR_LOG("event=prepare_message_failed msg_type={}", static_cast<std::int16_t>(T::MSG_TYPE));

    return -1;
}

template <typename T>
std::int32_t runtime::sendMessage(T& t, const MessageAddress& rDesAddr) noexcept
{
    // Get runtime message from template object
    Message* message = runtime::prepareMessage(t);
    if (RUNTIME_CORE_LIKELY(message))
    {
        // Forward to implementation function
        return detail::sendMessageImpl(t, message, rDesAddr);
    }

    RUNTIME_CORE_RUN_ERROR_LOG("event=prepare_message_failed msg_type={}", static_cast<std::int16_t>(T::MSG_TYPE));
    return -1;
}

namespace runtime::detail
{
    // Internal implementation: all callers guarantee message is non-null
    template <typename T>
    std::int32_t sendMessageImpl(T& t, Message* message, const MessageAddress& rDesAddr) noexcept
    {
        RUNTIME_CORE_ASSERT(message != nullptr && "sendMessageImpl: message must not be null");

        // Set destination service information
        message->setDesServiceType(rDesAddr.getServiceType());
        message->setDesServiceID(rDesAddr.getServiceID());

        // Attempt to send the message using the non-template sendMessage function
        if (RUNTIME_CORE_UNLIKELY(sendMessage(message, rDesAddr) != 0))
        {
            // Message sending failed, clean up resources associated with t and message
            runtime::destroyEncodedValue(t, message);

            // Guard tests and partial runtime setups where AppManager is not initialized.
            AppManager* appManager = AppManager::Instance();
            if (appManager != nullptr && appManager->isAppNotExited())
            {
                RUNTIME_CORE_RUN_WARNING_LOG_SUP("event=send_message_failed msg_type={} dest_svc_type={} dest_svc_id={}",
                                        message->getMsgType(), rDesAddr.getServiceType(), rDesAddr.getServiceID());
            }

            // Free the message memory
            runtime::deleteMessage(message);
            return -1;
        }

        // RUNTIME_CORE_RUN_INFO_LOG("send message succeed, msg type:{}", message->getMsgType());
        return 0;
    }
} // namespace runtime::detail

template <typename T>
void runtime::detail::setSyncMsgIDIfPresent(Message& message, const T& msg) noexcept
{
    if constexpr (hasSyncMsgID<T>::value)
    {
        message.setSyncMsgID(msg.m_sysID);
    }
}

template <typename T>
runtime::Message* runtime::prepareMessage(T& t) noexcept
{
    // Get required message size from template object
    std::size_t size = 0;
    t.getSerializedSize(size); // T must implement getSerializedSize

    // Allocate message using appropriate method
    runtime::Message* message = runtime::newMessage(size, T::MSG_TYPE); // T must have static MSG_TYPE

    // If allocation succeeded, encode the message body
    if (RUNTIME_CORE_LIKELY(message))
    {
        char* buf = message->getMsgBodyPtr();
        t.template encodeValue<NetItemEncoder>(buf); // T must implement encodeValue
        detail::setSyncMsgIDIfPresent(*message, t);
    }
    else
    {
        // Log error if message allocation failed
        RUNTIME_CORE_RUN_ERROR_LOG("event=allocate_message_failed msg_type={} size={}", 
                          static_cast<std::int16_t>(T::MSG_TYPE), size);
    }

    return message;
}

template <typename T>
inline std::int32_t runtime::sendMessage(T& t, const std::uint16_t serviceType, const std::uint16_t serviceID) noexcept
{
    const MessageAddress addr(serviceType, serviceID);

    return runtime::sendMessage(t, addr);
}

template <typename T>
inline std::int32_t runtime::sendMessage(T& t, const std::uint16_t serviceType) noexcept
{
    return runtime::sendMessage(t, serviceType, kInvalidId);
}
