// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/log.h"
#include "runtime_core/os/os_last_error.h"

/**
 * @brief Handles network errors for a client connection
 *
 * @tparam SERVICE_TYPE The service type using this client handler
 * @tparam REACTOR_HANDLER The reactor handler type
 * @param channelClientHandler Pointer to the client handler experiencing the network error
 *
 * @details Creates a reconnection timer and schedules a reconnection attempt,
 *          then releases the original handler resources
 */
template <typename HANDLER_TYPE>
void runtime::ChannelClientService::OnClientNetworkError(HANDLER_TYPE* channelClientHandler) noexcept
{
    if (!channelClientHandler)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("OnClientNetworkError called with null handler");
        return;
    }

    RUNTIME_CORE_RUN_INFO_LOG("ChannelClientService::HandleException");

    // Note: No need to explicitly call FreeCache() here
    // ReleaseHandler() will delete the handler, and ~IoHandler() will call FreeCache() automatically

    // Create a new reconnect timer handler using the original connection information
    auto reconnectTimerHandler = RUNTIME_CORE_NEW(runtime::ChannelClientService::ReconnectTimerHandler, *this, channelClientHandler->getRemoteAddr(), channelClientHandler->getLocalAddr(), channelClientHandler->getHandleID(), channelClientHandler->getProtType());
    if (!reconnectTimerHandler)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("malloc failed");
        this->ReleaseHandler(channelClientHandler);
        return;
    }

    try
    {
        // Add the timer handler to the tracking map
        const auto it = m_reconnectTimerHandlerMap.emplace(reconnectTimerHandler->m_handleID, reconnectTimerHandler);
        if (it.second)
        {
            // Successfully added to map, schedule the timer
            auto timerResult = this->setTimer(reconnectTimerHandler, m_reconnectTimeValue);
            if (timerResult)
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Failed to set reconnect timer: handle ID={}", reconnectTimerHandler->m_handleID);
                m_reconnectTimerHandlerMap.erase(reconnectTimerHandler->m_handleID);
                this->CancelTimer(reconnectTimerHandler);
                RUNTIME_CORE_DELETE(reconnectTimerHandler);
            }
        }
        else
        {
            // Duplicate handle ID, clean up and log warning
            RUNTIME_CORE_RUN_WARNING_LOG("repeat reconnect timer task");
            RUNTIME_CORE_DELETE(reconnectTimerHandler);
        }
    }
    catch (const std::exception& e)
    {
        // Handle standard exceptions during map insertion
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to add reconnect timer: handle ID={}, error={}", reconnectTimerHandler->m_handleID, e.what());
        RUNTIME_CORE_DELETE(reconnectTimerHandler);
    }
    catch (...)
    {
        // Handle any other exceptions during map insertion
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to add reconnect timer: handle ID={}, unknown error", reconnectTimerHandler->m_handleID);
        RUNTIME_CORE_DELETE(reconnectTimerHandler);
    }

    // Always release the original handler regardless of reconnection setup success
    this->ReleaseHandler(channelClientHandler);
}
