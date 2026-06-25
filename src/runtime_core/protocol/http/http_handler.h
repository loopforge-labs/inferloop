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
