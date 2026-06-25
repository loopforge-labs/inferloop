#pragma once

#include "runtime_core/protocol/channel/channel_socket_handler.h"

namespace runtime
{
    template <typename SERVICE_TYPE, typename REACTOR_HANDLER>
    using ChannelHandler = ChannelSocketHandler<SERVICE_TYPE, REACTOR_HANDLER>;
} // namespace runtime
