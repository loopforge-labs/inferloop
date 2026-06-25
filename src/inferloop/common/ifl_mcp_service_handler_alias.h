#pragma once

#include "common/exp_mcp_client_service_handler.h"
#include "common/exp_mcp_server_service_handler.h"

namespace SDP
{
template <typename SERVICE_TYPE, typename SERVICE_HANDLER>
using CIflMcpServerServiceHandlerBase =
    CExpMcpServerServiceHandlerBase<SERVICE_TYPE, SERVICE_HANDLER>;

template <typename SERVICE_TYPE>
using CIflMcpClientServiceHandler = CExpMcpClientServiceHandler<SERVICE_TYPE>;
} // namespace SDP
