// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

inline runtime::AppManager* runtime::AppManager::Instance() noexcept
{
    return m_appManager;
}

inline std::uint16_t runtime::AppManager::getNodeType() noexcept
{
    return m_nodeType;
}

inline void runtime::AppManager::setNodeType(const std::uint16_t nodeType) noexcept
{
    m_nodeType = nodeType;
}

inline std::uint16_t runtime::AppManager::getNodeID() noexcept
{
    return m_nodeID;
}

inline void runtime::AppManager::setNodeID(const std::uint16_t nodeID) noexcept
{
    m_nodeID = nodeID;
}

inline const std::string& runtime::AppManager::getWorkRoot() const noexcept
{
    return m_workRoot;
}

inline const std::string& runtime::AppManager::getProcessName() const noexcept
{
    return m_processName;
}

inline bool runtime::AppManager::isAppExited() const noexcept
{
    return !m_appRunning.load(std::memory_order_acquire);
}

inline bool runtime::AppManager::isAppNotExited() const noexcept
{
    return m_appRunning.load(std::memory_order_acquire);
}

inline void runtime::AppManager::Instance(AppManager* appManager) noexcept
{
    m_appManager = appManager;
}

