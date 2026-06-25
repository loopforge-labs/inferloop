// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/project_assert.h"

// Releases a given handler.
// It first attempts to close the handler. If Close() indicates
// that the handler does not manage its own deletion post-close,
// it is deleted here.
//
// Note: No need to explicitly call FreeCache() here.
// RUNTIME_CORE_DELETE will invoke ~IoHandler() which calls FreeCache() automatically.
template <typename HANDLER_TYPE>
void runtime::ChannelService::ReleaseHandler(HANDLER_TYPE* handler) noexcept
{
    RUNTIME_CORE_ASSERT(handler);   // Ensure handler is not null
    if (!handler->Close()) // If Close() returns false, it implies external deletion is needed
    {
        RUNTIME_CORE_DELETE(handler); // Delete the handler (destructor will call FreeCache)
    }
}