// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

template <typename SERVICE_TYPE, typename REACTOR_HANDLER>
template <typename... Args>
runtime::ChannelClientHandler<SERVICE_TYPE, REACTOR_HANDLER>::ChannelClientHandler(const IpAddress& rRemoteAddr, const IpAddress& localAddr, const PROT_TYPE protType, Args&&... args) noexcept
    : ChannelHandler<SERVICE_TYPE, REACTOR_HANDLER>(std::forward<Args>(args)...)
    , m_remoteAddr(rRemoteAddr)
    , m_localAddr(localAddr)
    , m_protType(protType)
{
}

template <typename SERVICE_TYPE, typename REACTOR_HANDLER>
inline const runtime::IpAddress& runtime::ChannelClientHandler<SERVICE_TYPE, REACTOR_HANDLER>::getRemoteAddr() const noexcept
{
    return m_remoteAddr;
}

template <typename SERVICE_TYPE, typename REACTOR_HANDLER>
inline const runtime::IpAddress& runtime::ChannelClientHandler<SERVICE_TYPE, REACTOR_HANDLER>::getLocalAddr() const noexcept
{
    return m_localAddr;
}

template <typename SERVICE_TYPE, typename REACTOR_HANDLER>
inline runtime::PROT_TYPE runtime::ChannelClientHandler<SERVICE_TYPE, REACTOR_HANDLER>::getProtType() const noexcept
{
    return m_protType;
}