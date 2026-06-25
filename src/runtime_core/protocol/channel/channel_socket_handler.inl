// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

template <typename SERVICE_TYPE, typename REACTOR_HANDLER>
template <typename... Args>
runtime::ChannelSocketHandler<SERVICE_TYPE, REACTOR_HANDLER>::ChannelSocketHandler(std::uint32_t handleID, Args&&... args) noexcept
    : REACTOR_HANDLER(std::forward<Args>(args)...)
    , m_handleID(handleID)
{
}

template <typename SERVICE_TYPE, typename REACTOR_HANDLER>
inline std::uint32_t runtime::ChannelSocketHandler<SERVICE_TYPE, REACTOR_HANDLER>::getHandleID() const noexcept
{
    return m_handleID;
}