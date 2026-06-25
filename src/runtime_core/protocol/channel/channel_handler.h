// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/protocol/channel/channel_socket_handler.h"

namespace runtime
{
    template <typename SERVICE_TYPE, typename REACTOR_HANDLER>
    using ChannelHandler = ChannelSocketHandler<SERVICE_TYPE, REACTOR_HANDLER>;
} // namespace runtime
