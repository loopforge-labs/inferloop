// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#if defined(ENABLE_AIO) && ENABLE_AIO
#include "runtime_core/protocol/http/http_aio_handler.h"
namespace runtime
{
    using CHttpHandler = CHttpAioHandler;
}
#else
#include "runtime_core/protocol/http/http_sio_handler.h"
namespace runtime
{
    using CHttpHandler = CHttpSioHandler;
}
#endif
