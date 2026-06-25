// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/project_assert.h"

#include "runtime_core/message_bit_fields.h"

inline std::size_t runtime::Message::calcMessageSize(const std::size_t msgBodyLen) noexcept
{
    // NOTE: Cannot use offsetof(Message, m_body) as Message is non-standard-layout
    // m_body[0] is a zero-length array (GCC extension) at the end of the struct
    // sizeof(Message) gives the size up to (but not including) m_body
    // Therefore: total_size = sizeof(Message) + msgBodyLen
    return sizeof(Message) + msgBodyLen;
}


inline void runtime::Message::setSrcMsgAddr(const MessageAddress& rSrcMsgAddr) noexcept
{
    m_srcMsgAddr = rSrcMsgAddr;
}

inline char* runtime::Message::getMsgPtr(char* msgBodyPtr) noexcept
{
    return msgBodyPtr + K_MSG_HEAD_SIZE - sizeof(Message);
}

inline char* runtime::Message::getMsgPtr() noexcept
{
    return m_body - K_MSG_HEAD_SIZE;
}

inline std::size_t runtime::Message::getMsgLen() const noexcept
{
    return m_msgBodyLen + K_MSG_HEAD_SIZE;
}

inline char* runtime::Message::getMsgBodyPtr() noexcept
{
    return m_body;
}

inline std::uint32_t runtime::Message::getMsgBodyLen() const noexcept
{
    return m_msgBodyLen;
}

inline void runtime::Message::setMsgBodyLen(const std::uint32_t msgBodyLen) noexcept
{
    m_msgBodyLen = msgBodyLen;
}

inline std::uint16_t runtime::Message::getMsgType() const noexcept
{
    return m_msgType;
}

inline void runtime::Message::setMsgType(const std::uint16_t messageType) noexcept
{
    m_msgType = messageType;
}

inline std::uint32_t runtime::Message::getSyncMsgID() const noexcept
{
    return m_syncMsgID;
}

inline void runtime::Message::setSyncMsgID(const std::uint32_t sysID) noexcept
{
    m_syncMsgID = sysID;
}

inline std::uint16_t runtime::Message::getSrcNodeType() const noexcept
{
    return m_srcMsgAddr.getNodeType();
}

inline void runtime::Message::setSrcNodeType(const std::uint16_t sourceNodeType) noexcept
{
    m_srcMsgAddr.setNodeType(sourceNodeType);
}

inline std::uint16_t runtime::Message::getSrcNodeID() const noexcept
{
    return m_srcMsgAddr.getNodeID();
}

inline void runtime::Message::setSrcNodeID(const std::uint16_t sourceNodeID) noexcept
{
    m_srcMsgAddr.setNodeID(sourceNodeID);
}

inline std::uint16_t runtime::Message::getSrcServiceType() const noexcept
{
    return m_srcMsgAddr.getServiceType();
}

inline void runtime::Message::setSrcServiceType(const std::uint16_t serviceType) noexcept
{
    m_srcMsgAddr.setServiceType(serviceType);
}

inline std::uint16_t runtime::Message::getSrcServiceID() const noexcept
{
    return m_srcMsgAddr.getServiceID();
}

inline void runtime::Message::setSrcServiceID(const std::uint16_t serviceID) noexcept
{
    m_srcMsgAddr.setServiceID(serviceID);
}

// Get service type (high 7 bits: bits 15-9)
inline std::uint16_t runtime::Message::getDesServiceType() const noexcept
{
    using namespace BitFields::DesSvcAddr;
    return static_cast<std::uint16_t>((m_desSvcAddr >> SERVICE_TYPE_SHIFT) & SERVICE_TYPE_MASK);
}

// Set service type (high 7 bits: bits 15-9)
inline void runtime::Message::setDesServiceType(const std::uint16_t serviceType) noexcept
{
    using namespace BitFields::DesSvcAddr;
    RUNTIME_CORE_ASSERT(serviceType <= SERVICE_TYPE_MASK); // ServiceType should be <= 127

    // Clear high 7 bits
    m_desSvcAddr &= SERVICE_TYPE_CLEAR_MASK;
    // Set new ServiceType (7 bits)
    m_desSvcAddr |= static_cast<std::uint16_t>((serviceType & SERVICE_TYPE_MASK) << SERVICE_TYPE_SHIFT);
}

// Get service ID (low 9 bits: bits 8-0)
inline std::uint16_t runtime::Message::getDesServiceID() const noexcept
{
    using namespace BitFields::DesSvcAddr;
    return static_cast<std::uint16_t>(m_desSvcAddr & SERVICE_ID_MASK);
}

// Set service ID (low 9 bits: bits 8-0)
inline void runtime::Message::setDesServiceID(const std::uint16_t serviceID) noexcept
{
    using namespace BitFields::DesSvcAddr;
    RUNTIME_CORE_ASSERT(serviceID <= SERVICE_ID_MASK); // ServiceID should be <= 511

    // Clear low 9 bits
    m_desSvcAddr &= SERVICE_ID_CLEAR_MASK;
    // Set new ServiceID (9 bits)
    m_desSvcAddr |= static_cast<std::uint16_t>(serviceID & SERVICE_ID_MASK);
}

inline runtime::MessageAddress& runtime::Message::getSrcMsgAddr() noexcept
{
    return m_srcMsgAddr;
}

inline const runtime::MessageAddress& runtime::Message::getSrcMsgAddr() const noexcept
{
    return m_srcMsgAddr;
}

inline void runtime::deleteMessage(Message* message) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(!message))
        return; // Safe to delete nullptr (mimics standard delete behavior)

    message->~Message();
    std::free(message);
}

inline runtime::Message* runtime::newMessage(const std::size_t size) noexcept
{
    return newMessage(size, runtime::kInvalidType);
}