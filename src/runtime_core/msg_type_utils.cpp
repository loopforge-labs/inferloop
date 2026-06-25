// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"
#include "runtime_core/msg_type_utils.h"

#include <string_view>

namespace runtime
{
    std::string_view getMsgTypeName(std::uint16_t msgType) noexcept
    {
        // Cast to MSG_TYPE enum for cleaner comparison
        const auto type = static_cast<MSG_TYPE>(msgType);
        
        switch (type)
        {
            case MSG_TYPE::kNull:
                return "kNull";
            case MSG_TYPE::kServiceStop:
                return "kServiceStop";
            case MSG_TYPE::kServiceExit:
                return "kServiceExit";
            case MSG_TYPE::kAcceptControlRequest:
                return "kAcceptControlRequest";
            case MSG_TYPE::kDispatcherInfoChange:
                return "kDispatcherInfoChange";
            case MSG_TYPE::kGarbageReclaim:
                return "kGarbageReclaim";
            case MSG_TYPE::kWriteLog:
                return "kWriteLog";
            case MSG_TYPE::kUserMsgBase:
                return "kUserMsgBase";
            default:
                // User-defined message types (>= kUserMsgBase)
                if (msgType >= static_cast<std::uint16_t>(MSG_TYPE::kUserMsgBase))
                {
                    return "USER_DEFINED_MSG";
                }
                return "UNKNOWN_MSG_TYPE";
        }
    }

} // namespace runtime
