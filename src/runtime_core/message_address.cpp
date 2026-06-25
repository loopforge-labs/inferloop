// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/project_assert.h"

#include "runtime_core/log.h"
#include "runtime_core/os/os_last_error.h"
#include "runtime_core/app_manager.h"
#include "runtime_core/message_address.h"
#include "runtime_core/message_bit_fields.h"

// Default constructor: Initialize with current process node information
runtime::MessageAddress::MessageAddress() noexcept
    : m_addr(((AppManager::getNodeType() & BitFields::MsgAddr::NODE_TYPE_MASK)
               << BitFields::MsgAddr::NODE_TYPE_SHIFT) |
              ((AppManager::getNodeID() & BitFields::MsgAddr::NODE_ID_MASK)
               << BitFields::MsgAddr::NODE_ID_SHIFT))
{
}

// Constructor: Explicit node and service information
runtime::MessageAddress::MessageAddress(const std::uint16_t nodeType, const std::uint16_t nodeID, const std::uint16_t serviceType, const std::uint16_t serviceID) noexcept
    : m_addr(((nodeType & BitFields::MsgAddr::NODE_TYPE_MASK)
               << BitFields::MsgAddr::NODE_TYPE_SHIFT) |
              ((nodeID & BitFields::MsgAddr::NODE_ID_MASK)
               << BitFields::MsgAddr::NODE_ID_SHIFT) |
              ((serviceType & BitFields::MsgAddr::SERVICE_TYPE_MASK)
               << BitFields::MsgAddr::SERVICE_TYPE_SHIFT) |
              ((serviceID & BitFields::MsgAddr::SERVICE_ID_MASK)))
{
    RUNTIME_CORE_ASSERT(nodeType <= BitFields::MsgAddr::NODE_TYPE_MASK);
    RUNTIME_CORE_ASSERT(nodeID <= BitFields::MsgAddr::NODE_ID_MASK);
    RUNTIME_CORE_ASSERT(serviceType <= BitFields::MsgAddr::SERVICE_TYPE_MASK);
    RUNTIME_CORE_ASSERT(serviceID <= BitFields::MsgAddr::SERVICE_ID_MASK);
}

// Constructor: Current node from AppManager, explicit service
runtime::MessageAddress::MessageAddress(const std::uint16_t serviceType, const std::uint16_t serviceID) noexcept
    : m_addr(((AppManager::getNodeType() & BitFields::MsgAddr::NODE_TYPE_MASK)
               << BitFields::MsgAddr::NODE_TYPE_SHIFT) |
              ((AppManager::getNodeID() & BitFields::MsgAddr::NODE_ID_MASK)
               << BitFields::MsgAddr::NODE_ID_SHIFT) |
              ((serviceType & BitFields::MsgAddr::SERVICE_TYPE_MASK)
               << BitFields::MsgAddr::SERVICE_TYPE_SHIFT) |
              ((serviceID & BitFields::MsgAddr::SERVICE_ID_MASK)))
{
    RUNTIME_CORE_ASSERT(serviceType <= BitFields::MsgAddr::SERVICE_TYPE_MASK);
    RUNTIME_CORE_ASSERT(serviceID <= BitFields::MsgAddr::SERVICE_ID_MASK);
}

[[nodiscard]] std::string runtime::MessageAddress::ToString() const noexcept
{
    // Use fmt::format for type-safe, efficient string formatting
    // Format: "NodeType:127, NodeID:511, ServiceType:127, ServiceID:511" (max ~60 chars)
    // fmt has SSO (Small String Optimization) for strings < 23 chars, perfect for our use case
    try
    {
        return fmt::format("NodeType:{}, NodeID:{}, ServiceType:{}, ServiceID:{}",
                           getNodeType(), getNodeID(), getServiceType(), getServiceID());
    }
    catch (const std::bad_alloc& e)
    {
        // OOM during string allocation (extremely rare)
        RUNTIME_CORE_SYS_ERROR_LOG("OOM in MessageAddress::ToString(): {} [NodeType={}, NodeID={}, ServiceType={}, ServiceID={}]",
                          e.what(), getNodeType(), getNodeID(), getServiceType(), getServiceID());
        return "[OOM]";
    }
    catch (const fmt::format_error& e)
    {
        // Should never happen with fixed format string
        RUNTIME_CORE_SYS_ERROR_LOG("fmt::format_error in MessageAddress::ToString(): {} [NodeType={}, NodeID={}, ServiceType={}, ServiceID={}]",
                          e.what(), getNodeType(), getNodeID(), getServiceType(), getServiceID());
        return "[format error]";
    }
}
