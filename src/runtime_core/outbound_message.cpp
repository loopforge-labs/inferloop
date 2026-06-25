// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"
#include "runtime_core/app_manager.h"
#include "runtime_core/dispatcher/dispatcher_center.h"
#include "runtime_core/outbound_message.h"

std::int32_t runtime::SendMsgToService(Message* message, std::uint16_t serviceType, std::uint16_t serviceID) noexcept
{
    if (serviceID)
    {
        return DispatcherCenter::Instance().SendMsgByTypeID(message, serviceType, serviceID);
    }

    return DispatcherCenter::Instance().SendMsgByType(message, serviceType);
}

std::int32_t runtime::sendMessage(Message* message, const MessageAddress& rDesAddr) noexcept
{
    const auto nodeType = rDesAddr.getNodeType();
    const auto nodeID = rDesAddr.getNodeID();

    const bool localNode = (nodeType == AppManager::getNodeType());
    const bool localNodeID = (nodeID == AppManager::getNodeID()) || (nodeID == kInvalidId);

    // Local routing: use service coordinates when target is on this node
    if (localNode && localNodeID)
    {
        return SendMsgToService(message, rDesAddr.getServiceType(), rDesAddr.getServiceID());
    }

    // Remote routing: use node coordinates as routing key for cross-node dispatcher
    return SendMsgToService(message, nodeType, nodeID);
}