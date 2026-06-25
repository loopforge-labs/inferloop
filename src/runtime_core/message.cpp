// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/log.h"
#include "runtime_core/os/os_last_error.h"
#include "runtime_core/message_encoding/serialization_codec.h"
#include "runtime_core/message.h"

runtime::Message::Message(const std::size_t msgBodyLen) noexcept
    : Message(msgBodyLen, 0)
{
}

runtime::Message::Message(const std::size_t msgBodyLen, const std::uint16_t msgType) noexcept
    : m_msgType(msgType)
    , m_desSvcAddr(0)
    , m_msgBodyLen(static_cast<std::uint32_t>(msgBodyLen))
    , m_syncMsgID(0)
    , m_next(nullptr)
    , m_service(nullptr)
{
}

runtime::Message* runtime::cloneMessage(Message* message) noexcept
{
    if (!message)
        return nullptr; // Check input

    Message* tmpMsg = newMessage(message->getMsgBodyLen());
    if (!tmpMsg)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Failed to allocate memory for cloning message type {}",
                          message->getMsgType());
        return nullptr;
    }

    tmpMsg->setMsgType(message->getMsgType());
    tmpMsg->setSrcMsgAddr(message->getSrcMsgAddr());
    tmpMsg->setDesServiceType(message->getDesServiceType());
    tmpMsg->setDesServiceID(message->getDesServiceID());
    tmpMsg->setSyncMsgID(message->getSyncMsgID());
    std::memcpy(tmpMsg->getMsgBodyPtr(), message->getMsgBodyPtr(), message->getMsgBodyLen());

    return tmpMsg;
}

#if defined(__clang_analyzer__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wanalyzer-mismatching-deallocation"
#endif

/**
 * Allocates and initializes a new runtime message
 *
 * @param size Size of the message body in bytes
 * @param msgType Type identifier for the message
 * @return Pointer to the newly created message, or nullptr if allocation failed
 */
runtime::Message* runtime::newMessage(const std::size_t size, const std::uint16_t msgType) noexcept
{
    // Calculate total message size
    const std::size_t totalSize = Message::calcMessageSize(size);

    // Use standard malloc for better compatibility on embedded platforms
    void* mem = std::malloc(totalSize);

    if (RUNTIME_CORE_LIKELY(mem))
    {
        // Directly pass size to constructor - no separate Init() call needed
        auto message = new (mem) Message(size, msgType);

        return message;
    }

    RUNTIME_CORE_SYS_ERROR_LOG("malloc failed, request size:{} bytes", totalSize);
    return nullptr;
}

#if defined(__clang_analyzer__)
#pragma clang diagnostic pop
#endif

void runtime::Message::Encode() noexcept
{
    char* code = m_body - K_MSG_HEAD_SIZE;

    NetItemEncoder::EncodeItem(code, m_msgBodyLen);
    NetItemEncoder::EncodeItem(code, m_msgType);
    m_srcMsgAddr.encode(code);
    RUNTIME_CORE_HTONX(m_desSvcAddr);
    std::memcpy(code, &m_desSvcAddr, sizeof(m_desSvcAddr));
}

void runtime::Message::Decode(char* code) noexcept
{
    NetItemDecoder::DecodeItemNoReturn(m_msgType, code);
    m_srcMsgAddr.decode(code);
    std::memcpy(&m_desSvcAddr, code, sizeof(m_desSvcAddr));
    RUNTIME_CORE_NTOHX(m_desSvcAddr);
}
