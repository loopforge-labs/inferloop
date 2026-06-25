#pragma once

#include "runtime_core/comm_def.h"

inline std::int32_t runtime::EpollReactor::RegisterPipeHandler(ReactorHandlerPtr serviceHandler) noexcept
{
    return this->RegisterHandler(serviceHandler, runtime::socket::kReadMask);
}
