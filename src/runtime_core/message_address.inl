// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstring>
#pragma once

#include "runtime_core/project_assert.h"

#include "runtime_core/utils/byte_order.h"
#include "runtime_core/message_bit_fields.h"

/**
 * @brief Get node type from address (bits 31-25, max 127)
 * @return Node type identifier (0-127)
 */
inline std::uint16_t runtime::MessageAddress::getNodeType() const noexcept
{
    using namespace BitFields::MsgAddr;
    return static_cast<std::uint16_t>((m_addr >> NODE_TYPE_SHIFT) & NODE_TYPE_MASK);
}

/**
 * @brief Set node type in address (bits 31-25)
 * @param nodeType Node type identifier (0-127)
 * @warning Values > 127 will trigger assertion in debug builds
 */
inline void runtime::MessageAddress::setNodeType(const std::uint16_t nodeType) noexcept
{
    using namespace BitFields::MsgAddr;
    RUNTIME_CORE_ASSERT(nodeType <= NODE_TYPE_MASK); // Max value: 127

    // Clear bits 31-25, preserve other fields
    m_addr &= NODE_TYPE_CLEAR_MASK; // 0x01FFFFFF

    // Set bits 31-25 with new node type
    m_addr |= ((nodeType & NODE_TYPE_MASK) << NODE_TYPE_SHIFT);
}

/**
 * @brief Get node ID from address (bits 24-16, max 511)
 * @return Node ID (0-511)
 */
inline std::uint16_t runtime::MessageAddress::getNodeID() const noexcept
{
    using namespace BitFields::MsgAddr;
    return static_cast<std::uint16_t>((m_addr >> NODE_ID_SHIFT) & NODE_ID_MASK);
}

/**
 * @brief Set node ID in address (bits 24-16)
 * @param nodeID Node ID (0-511)
 * @warning Values > 511 will trigger assertion in debug builds
 */
inline void runtime::MessageAddress::setNodeID(const std::uint16_t nodeID) noexcept
{
    using namespace BitFields::MsgAddr;
    RUNTIME_CORE_ASSERT(nodeID <= NODE_ID_MASK); // Max value: 511

    // Clear bits 24-16, preserve other fields
    m_addr &= NODE_ID_CLEAR_MASK; // 0xFE00FFFF

    // Set bits 24-16 with new node ID
    m_addr |= ((nodeID & NODE_ID_MASK) << NODE_ID_SHIFT);
}

/**
 * @brief Get service type from address (bits 15-9, max 127)
 * @return Service type identifier (0-127)
 */
inline std::uint16_t runtime::MessageAddress::getServiceType() const noexcept
{
    using namespace BitFields::MsgAddr;
    return static_cast<std::uint16_t>((m_addr >> SERVICE_TYPE_SHIFT) & SERVICE_TYPE_MASK);
}

/**
 * @brief Set service type in address (bits 15-9)
 * @param serviceType Service type identifier (0-127)
 * @warning Values > 127 will trigger assertion in debug builds
 */
inline void runtime::MessageAddress::setServiceType(const std::uint16_t serviceType) noexcept
{
    using namespace BitFields::MsgAddr;
    RUNTIME_CORE_ASSERT(serviceType <= SERVICE_TYPE_MASK); // Max value: 127

    // Clear bits 15-9, preserve other fields
    m_addr &= SERVICE_TYPE_CLEAR_MASK; // 0xFFFF01FF

    // Set bits 15-9 with new service type
    m_addr |= ((serviceType & SERVICE_TYPE_MASK) << SERVICE_TYPE_SHIFT);
}

/**
 * @brief Get service ID from address (bits 8-0, max 511)
 * @return Service ID (0-511)
 */
inline std::uint16_t runtime::MessageAddress::getServiceID() const noexcept
{
    using namespace BitFields::MsgAddr;
    return static_cast<std::uint16_t>(m_addr & SERVICE_ID_MASK);
}

/**
 * @brief Set service ID in address (bits 8-0)
 * @param serviceID Service ID (0-511)
 * @warning Values > 511 will trigger assertion in debug builds
 */
inline void runtime::MessageAddress::setServiceID(const std::uint16_t serviceID) noexcept
{
    using namespace BitFields::MsgAddr;
    RUNTIME_CORE_ASSERT(serviceID <= SERVICE_ID_MASK); // Max value: 511

    // Clear bits 8-0, preserve other fields
    m_addr &= SERVICE_ID_CLEAR_MASK; // 0xFFFFFE00

    // Set bits 8-0 with new service ID
    m_addr |= (serviceID & SERVICE_ID_MASK);
}

inline bool runtime::MessageAddress::operator==(const MessageAddress& addr) const noexcept
{
    return m_addr == addr.m_addr;
}

inline bool runtime::MessageAddress::operator!=(const MessageAddress& addr) const noexcept
{
    return m_addr != addr.m_addr;
}

inline bool runtime::MessageAddress::operator<(const MessageAddress& addr) const noexcept
{
    return m_addr < addr.m_addr;
}

inline void runtime::MessageAddress::getEncodeSize(std::size_t& size) const noexcept
{
    size += sizeof(m_addr);
}

inline void runtime::MessageAddress::encode(char*& code) const noexcept
{
    std::uint32_t temp = m_addr;
    RUNTIME_CORE_HTONX(temp);
    std::memcpy(code, &temp, sizeof(temp));
    code += sizeof(temp);
}

inline void runtime::MessageAddress::decode(char*& code) noexcept
{
    std::memcpy(&m_addr, code, sizeof(m_addr));
    RUNTIME_CORE_NTOHX(m_addr);
    code += sizeof(m_addr);
}
