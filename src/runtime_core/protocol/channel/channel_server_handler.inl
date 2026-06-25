// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

template <typename SERVICE_TYPE, typename REACTOR_HANDLER>
template <typename... Args>
runtime::ChannelServerHandler<SERVICE_TYPE, REACTOR_HANDLER>::ChannelServerHandler(Args&&... args) noexcept
    : ChannelHandler<SERVICE_TYPE, REACTOR_HANDLER>(std::forward<Args>(args)...)
{
}