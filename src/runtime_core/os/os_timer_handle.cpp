// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/log.h"
#include "runtime_core/os/os_last_error.h"
#include "runtime_core/os/os_timer_handle.h"
#include <sys/timerfd.h>
#include <unistd.h>

runtime::socket::handle_type runtime::socket::CreateTimerHandle(const std::uint32_t precisionMillis) noexcept
{
    int tmfd = ::timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
    if (tmfd == -1)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("timerfd_create failed");
        return RUNTIME_CORE_INVALID_HANDLE;
    }

    struct itimerspec new_value{};

    std::uint32_t effective_millis = precisionMillis > 0 ? precisionMillis : 1000;

    const std::uint32_t secs = effective_millis / 1000U;
    const std::uint32_t nsecs = (effective_millis % 1000U) * 1000000U;

    new_value.it_interval.tv_sec = static_cast<time_t>(secs);
    new_value.it_interval.tv_nsec = static_cast<long>(nsecs);
    new_value.it_value.tv_sec = static_cast<time_t>(secs);
    new_value.it_value.tv_nsec = static_cast<long>(nsecs);

    if (::timerfd_settime(tmfd, 0, &new_value, nullptr) == -1)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("timerfd_settime failed");
        ::close(tmfd);
        return RUNTIME_CORE_INVALID_HANDLE;
    }

    return tmfd;
}

void runtime::socket::CloseTimerHandle(runtime::socket::handle_type h) noexcept
{
    if (h < 0)
    {
        return;
    }

    ::close(h);
}
