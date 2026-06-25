// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

/**
 * @file event_fd_notifier.cpp
 * @brief Linux eventfd-based notifier implementation
 */

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/log.h"
#include "runtime_core/reactor/event_fd_notifier.h"
#include <fcntl.h>
#include <sys/eventfd.h>
#include <unistd.h>
#include "runtime_core/os/os_last_error.h"

namespace runtime
{
    EventFdNotifier::EventFdNotifier() noexcept
        : m_efd(-1)
    {
    }

    EventFdNotifier::~EventFdNotifier() noexcept
    {
        Close();
    }

    std::int32_t EventFdNotifier::Open() noexcept
    {
        if (RUNTIME_CORE_UNLIKELY(m_efd != -1))
        {
            errno = 0;
            if (::fcntl(m_efd, F_GETFD) != -1 || errno != EBADF)
            {
                return 0;
            }

            m_efd = -1;
        }

        const int flags = EFD_NONBLOCK;
        m_efd = ::eventfd(0, flags);
        if (RUNTIME_CORE_UNLIKELY(m_efd == -1))
        {
            RUNTIME_CORE_SYS_ERROR_LOG("Failed to create eventfd");
            return -1;
        }

        return 0;
    }

    void EventFdNotifier::Close() noexcept
    {
        if (m_efd != -1)
        {
            ::close(m_efd);
            m_efd = -1;
        }
    }

    runtime::socket::handle_type EventFdNotifier::getHandle() const noexcept
    {
        return m_efd;
    }

    void EventFdNotifier::Notify() const noexcept
    {
        const std::uint64_t value = 1;
        const ssize_t result = ::write(m_efd, &value, sizeof(value));

        if (RUNTIME_CORE_LIKELY(result == sizeof(value)))
        {
            return;
        }

        if (result == -1)
        {
#if EAGAIN != EWOULDBLOCK
            if (errno != EAGAIN && errno != EWOULDBLOCK)
#else
            if (errno != EAGAIN)
#endif
            {
                RUNTIME_CORE_SYS_ERROR_LOG("Failed to write to eventfd, fd={}", m_efd);
            }
        }
        else
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Partial write to eventfd: {} bytes, fd={}", result, m_efd);
        }
    }

    void EventFdNotifier::Recv() noexcept
    {
        std::uint64_t value = 0;
        ssize_t bytesRead;

        do
        {
            bytesRead = ::read(m_efd, &value, sizeof(value));
        } while (bytesRead == -1 && errno == EINTR);

        if (RUNTIME_CORE_LIKELY(bytesRead == sizeof(value)))
        {
            return;
        }

        if (bytesRead == -1)
        {
#if EAGAIN != EWOULDBLOCK
            if (errno != EAGAIN && errno != EWOULDBLOCK)
#else
            if (errno != EAGAIN)
#endif
            {
                RUNTIME_CORE_SYS_ERROR_LOG("Failed to read from eventfd, fd={}", m_efd);
            }
        }
        else if (bytesRead == 0)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("EOF on eventfd read, fd={}", m_efd);
        }
        else
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Incomplete read from eventfd: expected {} bytes, got {}, fd={}",
                                       sizeof(value),
                                       bytesRead,
                                       m_efd);
        }
    }

} // namespace runtime
