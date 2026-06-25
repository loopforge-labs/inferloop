// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/protocol/channel/channel_service.h" // Corresponding header file

// Default destructor implementation.
// This is appropriate as ChannelService does not directly own resources
// requiring custom cleanup, and its base class ChannelServiceBase
// is expected to have a virtual destructor.
runtime::ChannelService::~ChannelService() noexcept = default;

// Allocates a new unique handle ID.
// Ensures the returned ID is never 0, as 0 might be reserved.
std::uint32_t runtime::ChannelService::AllocHandleID() noexcept
{
    ++m_handleID;

    // Ensure the returned ID is never 0 (reserved value)
    if (RUNTIME_CORE_UNLIKELY(m_handleID == 0))
    {
        m_handleID = 1;
    }

    return m_handleID;
}