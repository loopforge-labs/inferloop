// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

/**
 * @file event_fd_notifier.h
 * @brief Linux eventfd-based notifier policy
 */

#pragma once

#include "runtime_core/export.h"

#include "runtime_core/os/os_def.h"

namespace runtime
{
    /**
     * @brief EventFD-based notifier (Linux-specific, best performance)
     *
     * @details Uses Linux eventfd(2) for cross-thread notification.
     * - Zero-copy notification mechanism
     * - Aggregates multiple notifications into single wakeup
     * - Compatible with epoll/poll
     */
    class RUNTIME_CORE_EXPORT EventFdNotifier
    {
    public:
        EventFdNotifier() noexcept;
        ~EventFdNotifier() noexcept;

        [[nodiscard]] std::int32_t Open() noexcept;
        void Close() noexcept;
        [[nodiscard]] runtime::socket::handle_type getHandle() const noexcept;
        void Notify() const noexcept;
        void Recv() noexcept;

    private:
        std::int32_t m_efd;
    };

} // namespace runtime
