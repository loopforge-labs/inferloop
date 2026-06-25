// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"

#include "runtime_core/project_assert.h"

#include "runtime_core/log.h"
#include "runtime_core/allocator.h"
#include "runtime_core/protocol/channel/channel_client_service.h"

#include "runtime_core/os/os_last_error.h"

void runtime::ChannelClientService::ReconnectTimerHandler::OnTimer() noexcept
{
    m_rChannelClientService.OnTimeout(this);
}

std::int32_t runtime::ChannelClientService::DoConnect(IpAddress& rRemoteAddr, const PROT_TYPE protType) noexcept
{
    return DoConnect(rRemoteAddr, nullptr, AllocHandleID(), protType);
}

void runtime::ChannelClientService::setReconnectTimeValue(const std::uint32_t reconnectTimeValue) noexcept
{
    m_reconnectTimeValue = reconnectTimeValue;
}

std::int32_t runtime::ChannelClientService::DoConnect(IpAddress& rRemoteAddr, const std::uint32_t handleID, const PROT_TYPE protType) noexcept
{
    return DoConnect(rRemoteAddr, nullptr, handleID, protType);
}

void runtime::ChannelClientService::ReleaseConnector(ProtocolChannelConnectorBase* connector) noexcept
{
    m_channelConnectorMap.erase(connector->getHandleID());
    ReleaseConnectorNoErase(connector);
}

runtime::ChannelClientService::ReconnectTimerHandler::ReconnectTimerHandler(ChannelClientService& rChannelClientService, const IpAddress& remoteAddr, const IpAddress& localAddr, const std::uint32_t handleID, const PROT_TYPE protType) noexcept
    : m_rChannelClientService(rChannelClientService)
    , m_remoteAddr(remoteAddr)
    , m_localAddr(localAddr)
    , m_handleID(handleID)
    , m_protType(protType)
{
}

runtime::ChannelClientService::ChannelClientService() noexcept
    : m_reconnectTimeValue(kReconnectTimeValueSeconds)
{
}

/**
 * @brief Performs cleanup when the client service is shutting down
 * @return Result code from the base class OnExit implementation
 */
std::int32_t runtime::ChannelClientService::OnExit() noexcept
{
    // C++17-compatible cleanup - iterate values more explicitly
    // Clean up all connectors
    for (auto& pair : m_channelConnectorMap)
    {
        if (auto* connector = pair.second)
        {
            connector->Close();
            RUNTIME_CORE_DELETE(connector);
        }
    }
    m_channelConnectorMap.clear();

    // Clean up all reconnect timer handlers
    for (auto& pair : m_reconnectTimerHandlerMap)
    {
        if (auto* handler = pair.second)
        {
            CancelTimer(handler);
            RUNTIME_CORE_DELETE(handler);
        }
    }
    m_reconnectTimerHandlerMap.clear();

    // Call base class implementation
    return ChannelService::OnExit();
}

/**
 * @brief Executes reconnection using information from timer handler
 * @param handler Pointer to reconnect timer handler containing connection parameters
 */
void runtime::ChannelClientService::ExecuteReconnect(ReconnectTimerHandler* handler) noexcept
{
    RUNTIME_CORE_ASSERT(handler);

    IpAddress* localAddr = handler->m_localAddr.getIpAddr().isEmpty()
        ? nullptr
        : &handler->m_localAddr;

    (void)DoConnect(handler->m_remoteAddr, localAddr,
                    handler->m_handleID, handler->m_protType);
}

void runtime::ChannelClientService::OnTimeout(ReconnectTimerHandler* reconnectTimerHandler) noexcept
{
    RUNTIME_CORE_RUN_INFO_LOG("ChannelClientService::ReconnectTimerHandler::time out, try reconnect, ip:{}, port:{}", reconnectTimerHandler->m_remoteAddr.getIpAddr().c_str(), reconnectTimerHandler->m_remoteAddr.getPort());

    // Use extracted common method
    ExecuteReconnect(reconnectTimerHandler);

    m_reconnectTimerHandlerMap.erase(reconnectTimerHandler->m_handleID);
    RUNTIME_CORE_DELETE(reconnectTimerHandler);
}

/**
 * @brief Initiates an asynchronous connection to a remote connection
 *
 * @param rRemoteAddr Remote address to connect to
 * @param localAddr Optional local address to bind to (nullptr for system-assigned)
 * @param handleID Unique identifier for this connection
 * @param protType Protocol type (TCP, UDP, etc.)
 * @param setTcpKeepAlive Whether to enable TCP keep-alive for TCP connections
 *
 * @ownership_semantics Connector Ownership and Exception Safety:
 *   - Connector is allocated and added to m_channelConnectorMap before Connect() is called.
 *   - On immediate Connect() failure:
 *     1. Connector is removed from map (it.erase)
 *     2. DoReconnect may schedule timer (transfers connector data, NOT pointer)
 *     3. Original connector is deleted (RUNTIME_CORE_DELETE)
 *   - On async success/failure: Connector stays in map until callback (OnConnectSucceed/Failed)
 *   - All failure paths ensure: either connector is in map OR it's been deleted (never leaked)
 *
 * @return 0 on success (connection initiated or reconnect scheduled), -1 on failure
 */
std::int32_t runtime::ChannelClientService::DoConnect(IpAddress& rRemoteAddr, IpAddress* localAddr, const std::uint32_t handleID, const PROT_TYPE protType, [[maybe_unused]] const bool setTcpKeepAlive) noexcept
{
    if (protType != PROT_TYPE::kTcp)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Only TCP connectors are retained in the trimmed runtime");
        return -1;
    }

    if (rRemoteAddr.getIpAddr().isEmpty() || !runtime::socket::isValidIPAddress(rRemoteAddr.getIpAddr().c_str()) || rRemoteAddr.getPort() == 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Invalid remote address");
        return -1;
    }

    static const IpAddress emptyAddr;
    const IpAddress& localAddrRef = (localAddr != nullptr) ? *localAddr : emptyAddr;

    ProtocolChannelConnectorBase* connector = RUNTIME_CORE_NEW(ChannelTcpConnector<ChannelClientService>, *this, handleID, rRemoteAddr, localAddrRef, protType);

    if (!connector)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("malloc failed");
        return -1;
    }

    try
    {
        // Add connector to tracking map
        const auto it = m_channelConnectorMap.emplace(handleID, connector);
        if (it.second)
        {
            // Use new simplified connector interface
            std::int32_t res = connector->StartConnect();

            // Handle immediate connection initiation failure
            if (res)
            {
                RUNTIME_CORE_RUN_WARNING_LOG("failed to initiate connect {}:{}.", rRemoteAddr.getIpAddr().c_str(), rRemoteAddr.getPort());
                // OWNERSHIP: Connector initiation failed, it won't call OnConnectFailed callback.
                // We must handle retry logic here. Remove from map first to maintain invariant:
                // "connector not in map = we own it and must delete it".
                m_channelConnectorMap.erase(handleID); // Remove from map as it's not active

                if (this->OnConnectFailedNotify(connector->getRemoteAddr(), connector->getHandleID())) // If true, NO retry
                {
                    // OWNERSHIP: No retry needed - we own connector, delete it and return failure
                    RUNTIME_CORE_DELETE(connector);
                    return -1; // Return error
                }
                else // Retry IS needed
                {
                    // OWNERSHIP: DoReconnect copies connector's address/id to a new timer handler.
                    // After DoReconnect, we still own connector and must delete it.
                    // The timer handler is a separate object with its own lifecycle.
                    this->DoReconnect(connector); // Pass the connector data to DoReconnect
                    RUNTIME_CORE_DELETE(connector);        // Delete the current failed connector instance
                    return 0;                      // Return success since reconnection is scheduled
                }
            }
            // If res is 0, async connection is in progress. connector remains in map.
            // OnConnectSucceeded or OnConnectFailed will be called by the connector.
            return 0; // Async connection successfully initiated
        }

        // Handle duplicate handle ID (emplace failed)
        RUNTIME_CORE_DELETE(connector); // connector was not added to map
        RUNTIME_CORE_RUN_WARNING_LOG("insert failed, repeated handle id:{}.", handleID);
        return -1;
    }
    catch (const std::exception& e)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to add connector: handle ID={}, error={}", handleID, e.what());
        RUNTIME_CORE_DELETE(connector);
        return -1;
    }
    catch (...)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to add connector: handle ID={}, unknown error", handleID);
        RUNTIME_CORE_DELETE(connector);
        return -1;
    }
}

std::int32_t runtime::ChannelClientService::DoConnect(IpAddress& rRemoteAddr, IpAddress* localAddr, const std::uint32_t handleID, const PROT_TYPE protType) noexcept
{
    return this->DoConnect(rRemoteAddr, localAddr, handleID, protType, true);
}

inline std::int32_t runtime::ChannelClientService::DoConnect(IpAddress& rRemoteAddr, IpAddress* localAddr, const std::uint32_t handleID, const bool setTcpKeepAlive) noexcept
{
    return this->DoConnect(rRemoteAddr, localAddr, handleID, PROT_TYPE::kTcp, setTcpKeepAlive);
}

std::int32_t runtime::ChannelClientService::DoConnect(IpAddress& rRemoteAddr, const std::uint32_t handleID, const bool setTcpKeepAlive) noexcept
{
    return DoConnect(rRemoteAddr, nullptr, handleID, setTcpKeepAlive);
}

std::int32_t runtime::ChannelClientService::DoConnect(IpAddress& rRemoteAddr, const bool setTcpKeepAlive) noexcept
{
    return DoConnect(rRemoteAddr, nullptr, AllocHandleID(), setTcpKeepAlive);
}

void runtime::ChannelClientService::OnConnectFailed(ProtocolChannelConnectorBase* connector) noexcept
{
    RUNTIME_CORE_RUN_WARNING_LOG("connect failed at {}:{}, LastError:{}.", connector->getRemoteAddr().getIpAddr().c_str(), connector->getRemoteAddr().getPort(), runtime::socket::getLastError());

    if (!OnConnectFailedNotify(connector->getRemoteAddr(), connector->getHandleID()))
    {
        DoReconnect(connector);
    }

    ReleaseConnector(connector);
}

/**
 * @brief Schedules a reconnection attempt for a failed connection
 * @param connector Pointer to the connector that failed to establish connection
 *
 * @ownership_note This function does NOT take ownership of connector.
 *   It only reads connector's address/id/protType to create a new ReconnectTimerHandler.
 *   Caller is responsible for deleting connector after this call.
 */
void runtime::ChannelClientService::DoReconnect(ProtocolChannelConnectorBase* connector) noexcept
{
    if (!connector)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("DoReconnect called with null connector");
        return;
    }

    const IpAddress& remoteAddr = connector->getRemoteAddr();

    RUNTIME_CORE_RUN_ERROR_LOG("connect failed at {}:{}.", remoteAddr.getIpAddr().c_str(), remoteAddr.getPort());
    m_reconnectTimerHandlerMap.erase(connector->getHandleID());

    auto handler = RUNTIME_CORE_NEW(ReconnectTimerHandler, *this, remoteAddr, connector->getLocalAddr(), connector->getHandleID(), connector->getProtType());
    if (!handler)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("malloc failed");
        return;
    }

    try
    {
        const auto it = m_reconnectTimerHandlerMap.emplace(handler->m_handleID, handler);
        if (!it.second)
        {
            RUNTIME_CORE_RUN_WARNING_LOG("repeat reconnect timer task");
            RUNTIME_CORE_DELETE(handler);
            return;
        }
    }
    catch (const std::exception& e)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Exception during reconnect timer setup: {}", e.what());
        RUNTIME_CORE_DELETE(handler);
        return;
    }
    catch (...)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Unknown exception during reconnect timer setup");
        RUNTIME_CORE_DELETE(handler);
        return;
    }

    if (this->setTimer(handler, m_reconnectTimeValue))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to set reconnect timer for handle ID={}", handler->m_handleID);
        m_reconnectTimerHandlerMap.erase(handler->m_handleID);
        RUNTIME_CORE_DELETE(handler);
    }
}

void runtime::ChannelClientService::OnConnectSucceed(ProtocolChannelConnectorBase* connector, runtime::socket::handle_type handle) noexcept
{
    OnConnectSucceedSocket(connector, handle);
}

void runtime::ChannelClientService::OnConnectSucceedSocket(ProtocolChannelConnectorBase* connector, const runtime::socket::handle_type handle) noexcept
{
    if (this->OnChannelConnected(handle, connector->getHandleID(), connector->getRemoteAddr(), connector->getLocalAddr(), connector->getProtType()))
    {
    }
    else
    {
        RUNTIME_CORE_RUN_ERROR_LOG("AllocChannelClientHandler() failed");
    }
    this->ReleaseConnector(connector);
}

void runtime::ChannelClientService::ReconnectImmediately(const std::uint32_t handleID) noexcept
{
    if (const auto it = m_reconnectTimerHandlerMap.find(handleID); m_reconnectTimerHandlerMap.end() != it)
    {
        ReconnectTimerHandler* reconnectTimerHandler = it->second;

        // Use extracted common method
        ExecuteReconnect(reconnectTimerHandler);

        CancelTimer(reconnectTimerHandler);
        m_reconnectTimerHandlerMap.erase(it);
        RUNTIME_CORE_DELETE(reconnectTimerHandler);
    }
}

void runtime::ChannelClientService::ReleaseConnectorNoErase(ProtocolChannelConnectorBase* connector) noexcept
{
    connector->Close();
    RUNTIME_CORE_DELETE(connector);
}

/**
 * @brief Cancels all existing and pending connections to a specific IP address
 * @param ipAddr The IP address for which all connection attempts should be canceled
 */
void runtime::ChannelClientService::CancelConnect(const IpAddress& ipAddr) noexcept
{
    // Cancel active connectors matching the target IP address
    for (auto it = m_channelConnectorMap.begin(); it != m_channelConnectorMap.end();)
    {
        if (ProtocolChannelConnectorBase* connector = it->second; connector->getRemoteAddr() == ipAddr)
        {
            it = m_channelConnectorMap.erase(it);
            ReleaseConnectorNoErase(connector);
        }
        else
        {
            ++it;
        }
    }

    // Cancel pending reconnection timers matching the target IP address
    for (auto it = m_reconnectTimerHandlerMap.begin(); it != m_reconnectTimerHandlerMap.end();)
    {
        if (ReconnectTimerHandler* reconnectTimerHandler = it->second; reconnectTimerHandler->m_remoteAddr == ipAddr)
        {
            it = m_reconnectTimerHandlerMap.erase(it);
            CancelTimer(reconnectTimerHandler);
            RUNTIME_CORE_DELETE(reconnectTimerHandler);
        }
        else
        {
            ++it;
        }
    }
}

/**
 * @brief Disconnects a client connection based on its handle ID
 * @param handleID The unique identifier of the connection to disconnect
 *
 * @note Renamed from DisClientConnect to DisconnectByHandleID for naming consistency
 */
void runtime::ChannelClientService::DisconnectByHandleID(const std::uint32_t handleID) noexcept
{
    if (const auto cn_it = m_channelConnectorMap.find(handleID); cn_it == m_channelConnectorMap.end())
    {
        // Handle ID not found in active connectors, check in reconnect timers
        if (const auto rth_it = m_reconnectTimerHandlerMap.find(handleID); rth_it != m_reconnectTimerHandlerMap.end())
        {
            ReconnectTimerHandler* reconnectTimerHandler = rth_it->second;

            m_reconnectTimerHandlerMap.erase(rth_it);
            CancelTimer(reconnectTimerHandler);
            RUNTIME_CORE_DELETE(reconnectTimerHandler);
        }
    }
    else
    {
        // Handle ID found in active connectors
        ProtocolChannelConnectorBase* connector = cn_it->second;

        m_channelConnectorMap.erase(cn_it);
        ReleaseConnectorNoErase(connector);
    }
}

std::int32_t runtime::ChannelClientService::OnConnectFailedNotify(const IpAddress& remoteAddr, const std::uint32_t handleID) noexcept
{
    RUNTIME_CORE_RUN_ERROR_LOG("connect failed, remote addr:{}, handle id:{}", remoteAddr.getIpAddr().c_str(), handleID);

    return 0;
}

bool runtime::ChannelClientService::OnChannelConnected([[maybe_unused]] runtime::socket::handle_type handle, std::uint32_t handleID, const IpAddress& rRemoteAddr,
     [[maybe_unused]] const IpAddress& localAddr, [[maybe_unused]] PROT_TYPE protType) noexcept
{
    RUNTIME_CORE_RUN_INFO_LOG("connect succeed, remote addr:{}, handle id:{}", rRemoteAddr.getIpAddr().c_str(), handleID);

    return true;
}
