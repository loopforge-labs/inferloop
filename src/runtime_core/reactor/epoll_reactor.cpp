// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/project_assert.h"

#include "runtime_core/log.h"
#include <sys/epoll.h>

#include "runtime_core/utils/bit_utils.h"
#include "runtime_core/configure/configure.h"
#include "runtime_core/reactor/epoll_reactor.h"
#include "runtime_core/reactor/reactor_utils.h"

#include "runtime_core/os/os_last_error.h"

runtime::EpollReactor::EpollHandlerWrapper::EpollHandlerWrapper(EpollHandler* handler) noexcept
    : m_handler(handler)
    , m_next(nullptr)
{
}

runtime::EpollReactor::EpollHandler::EpollHandler() noexcept
    : m_handlerWrapper(nullptr)
{
}

runtime::EpollReactor::EpollHandler::EpollHandler(runtime::socket::handle_type handle) noexcept
    : ReactorHandler(handle)
    , m_handlerWrapper(nullptr)
{
}

runtime::EpollReactor::EpollHandler::EpollHandler(const runtime::socket::SocketView socket) noexcept
    : ReactorHandler(socket)
    , m_handlerWrapper(nullptr)
{
}

runtime::EpollReactor::EpollHandlerWrapper* runtime::EpollReactor::EpollHandler::getHandlerWrapper() noexcept
{
    return m_handlerWrapper;
}

runtime::EpollReactor::EpollHandler::~EpollHandler() = default;

void runtime::EpollReactor::EpollHandler::setHandlerWrapper(EpollHandlerWrapper* handlerWrapper) noexcept
{
    m_handlerWrapper = handlerWrapper;
}

runtime::EpollReactor::ChannelHandler::ChannelHandler() noexcept = default;
runtime::EpollReactor::ChannelHandler::ChannelHandler(runtime::socket::handle_type handle) noexcept
    : EpollHandler(handle)
{
}

std::int32_t runtime::EpollReactor::ChannelHandler::RegisterPipeHandler(EpollReactor& reactor) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(reactor.RegisterHandler(this, runtime::socket::kReadMask) != 0))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("register pipe handler  failed");

        return -1;
    }

    return 0;
}

std::int32_t runtime::EpollReactor::ChannelHandler::UnregisterPipeHandler(EpollReactor& reactor) noexcept
{
    return reactor.UnregisterHandler(this, runtime::socket::kAllEventsMask);
}

runtime::EpollReactor::EpollReactor() noexcept
    : m_poll_fd(-1)
    , m_reclaimHandlerWrapper(nullptr)
    , m_events(nullptr)
{
}

runtime::EpollReactor::~EpollReactor() noexcept
{
    RUNTIME_CORE_ASSERT(-1 == m_poll_fd);
}

/**
 * @brief Initialize epoll reactor with event array and epoll instance
 * 
 * Initialization sequence:
 * 1. Load and validate max_fds configuration
 * 2. Allocate epoll events array
 * 3. Create epoll instance (EPOLL_CLOEXEC)
 * 4. Initialize base task
 * 
 * @return 0 on success, -1 on failure
 * @note Partial failures are cleaned up automatically
 */
std::int32_t runtime::EpollReactor::OnInit() noexcept
{
    // Load max file descriptors from config (fallback to default on failure)
    if (RUNTIME_CORE_UNLIKELY(runtime::Config::getProfileInteger("max_fds", m_maxFds) == -1))
    {
        RUNTIME_CORE_RUN_DEBUG_LOG_SUP("No valid 'max_fds' config, using default={}", K_MAX_FDS);
        m_maxFds = K_MAX_FDS;
    }

    // Validate max_fds range
    static constexpr std::int32_t MAX_EPOLL_FD_LIMIT = 65536;
    if (RUNTIME_CORE_UNLIKELY(m_maxFds <= 0 || m_maxFds > MAX_EPOLL_FD_LIMIT))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Invalid max_fds={}, using default={}", m_maxFds, K_MAX_FDS);
        m_maxFds = K_MAX_FDS;
    }

    // Allocate epoll events array
    m_events = new (std::nothrow) epoll_event[static_cast<std::size_t>(m_maxFds)]();
    if (RUNTIME_CORE_UNLIKELY(!m_events))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to allocate epoll events array, size={}", m_maxFds);
        return -1;
    }

    // Create epoll instance with CLOEXEC flag (auto-close on exec)
    m_poll_fd = ::epoll_create1(EPOLL_CLOEXEC);
    if (RUNTIME_CORE_UNLIKELY(m_poll_fd == -1))
    {
        RUNTIME_CORE_SYS_ERROR_LOG("epoll_create1 failed");
        delete[] m_events;
        m_events = nullptr;
        return -1;
    }

    // Initialize base task
    if (RUNTIME_CORE_UNLIKELY(Task::OnInit() != 0))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Task::OnInit failed");
        ::close(m_poll_fd);
        m_poll_fd = -1;
        delete[] m_events;
        m_events = nullptr;
        return -1;
    }

    return 0;
}

/**
 * @brief Cleanup epoll reactor during shutdown
 * 
 * Cleanup sequence:
 * 1. Deallocate handler wrappers (deferred deletion list)
 * 2. Close epoll file descriptor
 * 3. Free epoll events array
 * 4. Call base task exit
 * 
 * @return Result from Task::OnExit()
 * @note Continues cleanup even if individual steps fail
 */
std::int32_t runtime::EpollReactor::OnExit() noexcept
{
    // Step 1: Cleanup handler wrappers
    ClearHandlerWrapper();

    // Step 2: Close epoll FD
    if (RUNTIME_CORE_LIKELY(m_poll_fd != -1))
    {
        if (RUNTIME_CORE_UNLIKELY(::close(m_poll_fd) == -1))
        {
            RUNTIME_CORE_SYS_ERROR_LOG("Failed to close epoll fd={}", m_poll_fd);
        }
        m_poll_fd = -1;
    }

    // Step 3: Free events array
    if (RUNTIME_CORE_LIKELY(m_events != nullptr))
    {
        delete[] m_events;
        m_events = nullptr;
    }

    // Step 4: Call base task exit
    const int result = Task::OnExit();
    if (RUNTIME_CORE_UNLIKELY(result != 0))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Task::OnExit failed, ret={}", result);
    }

    return result;
}

/**
 * @brief Register handler with epoll to monitor specified events
 * 
 * Operation types:
 * - EPOLL_CTL_ADD: First registration (oldMask == 0)
 * - EPOLL_CTL_MOD: Modify existing registration (oldMask != 0)
 * 
 * @param serviceHandler Handler to register
 * @param mask Event mask (READ/WRITE/ACCEPT/CONNECT)
 * @return 0 on success, -1 on failure (state restored)
 * @note Supports MOD->ADD fallback for ENOENT recovery
 */
std::int32_t runtime::EpollReactor::RegisterHandler(ReactorHandlerPtr serviceHandler, const runtime::socket::react_mask_t mask) noexcept
{
    // Validate handler pointer
    if (RUNTIME_CORE_UNLIKELY(!serviceHandler))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Null handler, mask=0x{:X}", mask);
        return -1;
    }

    const int fd = serviceHandler->getHandle();
    if (RUNTIME_CORE_UNLIKELY(fd == RUNTIME_CORE_INVALID_HANDLE))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Invalid fd, handler={}", static_cast<void*>(serviceHandler));
        return -1;
    }

    // Validate event mask via shared utility
    if (RUNTIME_CORE_UNLIKELY(ReactorUtils::ValidateEventMask(mask, fd, serviceHandler) != 0))
    {
        return -1;
    }

    // Update handler mask
    const runtime::socket::react_mask_t oldMask = serviceHandler->getServiceMask();
    const runtime::socket::react_mask_t newMask = serviceHandler->setServiceMask(mask);

    // Early return if no change
    if (RUNTIME_CORE_UNLIKELY(newMask == oldMask))
    {
        return 0;
    }

    EpollHandlerWrapper* handlerWrapper = nullptr;
    int epollOp;

    // Determine operation: ADD (first time) or MOD (update existing)
    if (RUNTIME_CORE_LIKELY(oldMask == 0))
    {
        // First registration: allocate wrapper
        RUNTIME_CORE_ASSERT(serviceHandler->getHandlerWrapper() == nullptr);

        handlerWrapper = this->Allocate<EpollHandlerWrapper>(serviceHandler);
        if (RUNTIME_CORE_UNLIKELY(!handlerWrapper))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to allocate wrapper, fd={}", fd);
            serviceHandler->resetServiceMask();
            return -1;
        }

        serviceHandler->setHandlerWrapper(handlerWrapper);
        epollOp = EPOLL_CTL_ADD;
    }
    else
    {
        // Modify existing registration
        handlerWrapper = serviceHandler->getHandlerWrapper();
        if (RUNTIME_CORE_UNLIKELY(!handlerWrapper))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Inconsistent state: fd={} has mask but no wrapper", fd);
            serviceHandler->resetServiceMask();
            serviceHandler->setServiceMask(oldMask);
            return -1;
        }
        epollOp = EPOLL_CTL_MOD;
    }

    // Configure epoll event
    struct epoll_event ev = {};
    ev.events = runtime::EpollReactor::getEvent(newMask);
    ev.data.ptr = handlerWrapper;

    // Execute epoll_ctl (ADD or MOD)
    if (RUNTIME_CORE_LIKELY(::epoll_ctl(m_poll_fd, epollOp, fd, &ev) == 0))
    {
        return 0;  // Success
    }

    // Handle epoll_ctl failure
    const int err = errno;
    RUNTIME_CORE_SYS_ERROR_LOG("epoll_ctl failed, op={}, fd={}, errno={}",
                      epollOp == EPOLL_CTL_ADD ? "ADD" : "MOD", fd, err);

    // CRITICAL: MOD ENOENT indicates state corruption - do NOT retry as ADD
    // Reasons:
    // 1. Handler expects MOD (oldMask != 0), not ADD semantics
    // 2. handlerWrapper already exists, should not be used for new ADD
    // 3. fd may have been closed/reused, causing event misrouting
    // 4. State inconsistency: handler has oldMask but epoll doesn't have this fd
    if (epollOp == EPOLL_CTL_MOD && err == ENOENT)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("CRITICAL: MOD ENOENT indicates state corruption, fd={}, oldMask=0x{:X}", 
                          fd, oldMask);
    }

    // Rollback on failure
    if (epollOp == EPOLL_CTL_ADD)
    {
        serviceHandler->setHandlerWrapper(nullptr);
        this->Deallocate(handlerWrapper);
    }
    serviceHandler->resetServiceMask();
    serviceHandler->setServiceMask(oldMask);

    return -1;
}

/**
 * @brief Unregister handler from epoll (full or partial)
 * 
 * Operation types:
 * - EPOLL_CTL_DEL: Full unregister (newMask == 0)
 * - EPOLL_CTL_MOD: Partial unregister (newMask != 0)
 * 
 * @param serviceHandler Handler to unregister
 * @param mask Event mask to clear
 * @return 0 on success, -1 on failure (state restored)
 * @note Supports MOD->ADD fallback for ENOENT, DEL tolerates ENOENT/EBADF
 */
std::int32_t runtime::EpollReactor::UnregisterHandler(ReactorHandlerPtr serviceHandler, const runtime::socket::react_mask_t mask) noexcept
{
    // Validate handler pointer
    if (RUNTIME_CORE_UNLIKELY(!serviceHandler))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Null handler, mask=0x{:X}", mask);
        return -1;
    }

    const int fd = serviceHandler->getHandle();
    if (RUNTIME_CORE_UNLIKELY(fd == RUNTIME_CORE_INVALID_HANDLE))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Invalid fd, handler={}", static_cast<void*>(serviceHandler));
        return -1;
    }

    // Validate event mask via shared utility
    if (RUNTIME_CORE_UNLIKELY(ReactorUtils::ValidateEventMask(mask, fd, serviceHandler) != 0))
    {
        return -1;
    }

    // Update handler mask
    const auto oldMask = serviceHandler->getServiceMask();
    const auto newMask = serviceHandler->clearServiceMask(mask);

    // Early return if no change
    if (RUNTIME_CORE_UNLIKELY(newMask == oldMask))
    {
        return 0;
    }

    // Get handler wrapper
    auto* handlerWrapper = serviceHandler->getHandlerWrapper();
    if (RUNTIME_CORE_UNLIKELY(!handlerWrapper))
    {
        // Inconsistent state: has mask but no wrapper
        serviceHandler->resetServiceMask();
        serviceHandler->setServiceMask(oldMask);
        RUNTIME_CORE_RUN_WARNING_LOG("Inconsistent state: fd={} has mask but no wrapper", fd);
        return 0;
    }

    // Determine operation: DEL (full) or MOD (partial)
    int epollOp;
    const bool fullUnregister = (runtime::isBitDisabled(newMask, runtime::socket::kReadMask) &&
        runtime::isBitDisabled(newMask, runtime::socket::kWriteMask) &&
        runtime::isBitDisabled(newMask, runtime::socket::kAcceptMask) &&
        runtime::isBitDisabled(newMask, runtime::socket::kConnectMask));

    if (fullUnregister)
    {
        serviceHandler->resetServiceMask();
        epollOp = EPOLL_CTL_DEL;
    }
    else
    {
        epollOp = EPOLL_CTL_MOD;
    }

    // Configure epoll event
    struct epoll_event ev = {};
    ev.events = runtime::EpollReactor::getEvent(newMask);
    ev.data.ptr = handlerWrapper;

    // Execute epoll_ctl (DEL or MOD)
    if (RUNTIME_CORE_LIKELY(::epoll_ctl(m_poll_fd, epollOp, fd, epollOp == EPOLL_CTL_DEL ? nullptr : &ev) == 0))
    {
        // Success: cleanup for DEL operation
        if (epollOp == EPOLL_CTL_DEL)
        {
            serviceHandler->resetServiceMask();
            handlerWrapper->m_handler = nullptr;  // Deferred deletion
            PushHandlerWrapper(handlerWrapper);
            serviceHandler->setHandlerWrapper(nullptr);
        }
        return 0;
    }

    // Handle epoll_ctl failure
    const int errCode = errno;

    // If the epoll instance itself is invalid, the handler is still registered in
    // the real reactor state. Roll back instead of freeing a wrapper still stored
    // in the kernel event data.
    if (epollOp == EPOLL_CTL_DEL && errCode == EBADF && m_poll_fd == RUNTIME_CORE_INVALID_HANDLE)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("epoll_ctl DEL failed because epoll fd is invalid, fd={}, errno={}", fd, errCode);
        serviceHandler->resetServiceMask();
        serviceHandler->setServiceMask(oldMask);
        return -1;
    }

    // Quietly handle known "state corruption" scenarios during DEL
    // EBADF/ENOENT usually means the fd was already closed/removed by the OS or another thread
    if (epollOp == EPOLL_CTL_DEL && (errCode == ENOENT || errCode == EBADF))
    {
        // If app is exiting, this is expected behavior (fds closed by destructors)
        if (AppManager::Instance()->isAppExited())
        {
            RUNTIME_CORE_RUN_FINE_LOG("Ignored DEL error during shutdown: fd={} errno={}", fd, errCode);
        }
        else
        {
            // Runtime error: warn but recover
            RUNTIME_CORE_RUN_WARNING_LOG("State corruption: DEL failed, fd={} not in epoll (errno={}), oldMask=0x{:X}",
                                fd, errCode, oldMask);
        }
        
        // Cleanup: prevent memory leak and sync state to reality
        serviceHandler->resetServiceMask();         // Sync mask to kernel state (not in epoll)
        handlerWrapper->m_handler = nullptr;       // Mark for deferred deletion
        PushHandlerWrapper(handlerWrapper);         // Recycle wrapper (prevent leak)
        serviceHandler->setHandlerWrapper(nullptr); // Detach from handler
        
        return 0;  // Treated as success (state is now consistent: handler unbound, fd removed)
    }

    RUNTIME_CORE_SYS_ERROR_LOG("epoll_ctl failed, op={}, fd={}, errno={}",
                      epollOp == EPOLL_CTL_DEL ? "DEL" : "MOD", fd, errCode);

    // All other failures: rollback to oldMask
    serviceHandler->resetServiceMask();
    serviceHandler->setServiceMask(oldMask);
    return -1;
}

void runtime::EpollReactor::PushHandlerWrapper(EpollHandlerWrapper* handlerWrapper) noexcept
{
    handlerWrapper->m_next = m_reclaimHandlerWrapper;
    m_reclaimHandlerWrapper = handlerWrapper;
}

/**
 * @brief Deallocate handler wrappers in deferred deletion list
 * 
 * Called after each epoll_wait iteration to safely reclaim wrapper memory.
 * Wrappers are added to this list when handlers unregister during event processing.
 */
void runtime::EpollReactor::ClearHandlerWrapper() noexcept
{
    while (m_reclaimHandlerWrapper)
    {
        auto tempHandlerWrapper = m_reclaimHandlerWrapper;
        m_reclaimHandlerWrapper = m_reclaimHandlerWrapper->m_next;
        this->Deallocate(tempHandlerWrapper);
    }
}

/**
 * @brief Main epoll event loop (reactor core)
 * 
 * Optimizations:
 * 1. Member variable caching (reduce dereferencing)
 * 2. Branch prediction hints (RUNTIME_CORE_LIKELY/UNLIKELY)
 * 3. Nginx-style error recovery
 * 4. Event prioritization (exception > input > output)
 * 5. Deferred wrapper deletion (prevents UAF)
 * 
 * @note Loops until isKeepRunning() returns false (shutdown requested)
 */
void runtime::EpollReactor::OnRun() noexcept
{
    constexpr std::uint32_t kErrorOrHangupMask = EPOLLERR | EPOLLHUP;
    constexpr std::uint32_t kForcedIoMask = EPOLLIN | EPOLLOUT;

    // Cache member variables (hot loop optimization)
    const int poll_fd = m_poll_fd;
    const int max_fds = m_maxFds;
    epoll_event* const events = m_events;

    // Main event loop
    while (RUNTIME_CORE_LIKELY(this->isKeepRunning()))
    {
        // epoll_wait: block until events occur (-1 = infinite timeout)
        const int nfds = ::epoll_wait(poll_fd, events, max_fds, -1);

        // Fast path: process events
        if (RUNTIME_CORE_LIKELY(nfds > 0))
        {
            epoll_event* it = events;
            epoll_event* const end = events + nfds;
            
            for (; it != end; ++it)
            {
                const auto& ev = *it;
                const std::uint32_t rawEvents = ev.events;
                auto* const wrapper = static_cast<EpollHandlerWrapper*>(ev.data.ptr);
                RUNTIME_CORE_ASSERT_MSG(wrapper, "Null wrapper in epoll event");

                // Check if handler was unregistered (deferred deletion)
                ServiceHandler* handler = wrapper->m_handler;
                if (RUNTIME_CORE_UNLIKELY(!handler))
                {
                    // Handler unregistered during this epoll_wait batch
                    continue;
                }

                // Nginx-style error/hangup handling:
                // When EPOLLERR or EPOLLHUP is received, force EPOLLIN|EPOLLOUT
                // so the handler's read/write methods can discover the error naturally
                // (read() returns 0 for EOF, or -1 for error; write() returns -1).
                // This avoids the need for separate HandleException logic and ensures
                // any buffered data is read before the connection is closed.
                // Reference: nginx/src/event/modules/ngx_epoll_module.c
                const std::uint32_t revents = RUNTIME_CORE_LIKELY((rawEvents & kErrorOrHangupMask) == 0U)
                    ? rawEvents
                    : (rawEvents | kForcedIoMask);

                // Process input events (EPOLLIN)
                if ((revents & EPOLLIN))
                {
                    handler->HandleInput();

                    // Re-check: HandleInput may have unregistered handler
                    handler = wrapper->m_handler;
                    if (RUNTIME_CORE_UNLIKELY(!handler))
                    {
                        continue;
                    }
                }

                // Process output events (EPOLLOUT)
                if (revents & EPOLLOUT)
                {
                    handler->HandleOutput();
                }
            }
        }
        // Slow path: epoll_wait error
        else if (RUNTIME_CORE_UNLIKELY(nfds == -1))
        {
            const int err = errno;

            // Recoverable: EINTR (signal interruption)
            if (err == EINTR)
            {
                continue;
            }

            RUNTIME_CORE_SYS_ERROR_LOG("epoll_wait failed, errno={}", err);

            // Nginx-style recovery: retry non-fatal errors
            if (err != EINVAL && err != EBADF)
            {
                RUNTIME_CORE_RUN_WARNING_LOG("Transient error, sleeping 100ms before retry");
                usleep(100000);
                continue;
            }

            // Fatal error: exit loop
            RUNTIME_CORE_RUN_ERROR_LOG("Fatal epoll error (EINVAL/EBADF), exiting");
            break;
        }

        // Deferred deletion: cleanup wrapper list
        if (RUNTIME_CORE_UNLIKELY(m_reclaimHandlerWrapper != nullptr))
        {
            ClearHandlerWrapper();
        }
    }
}

std::uint32_t runtime::EpollReactor::getEvent(const runtime::socket::react_mask_t mask) noexcept
{
    // Subscribe to exception events explicitly.
    // Some kernels do not report them reliably unless they are requested.
    // - When peer is killed (kill -9), kernel sends RST packet
    // - RST triggers EPOLLERR, NOT EPOLLIN or EPOLLRDHUP
    // - If EPOLLERR not subscribed, epoll_wait() never returns the event
    // - Connection appears "stuck" because HandleException() is never called
    // // Why "first 3 reconnects OK, 4th fails"?
    // - Timing race: if recv() is called before epoll_wait(), recv() detects error
    // - But if epoll_wait() blocks when RST arrives, and EPOLLERR not subscribed,
    // epoll_wait() never wakes up → permanent hang
    // // Solution: Always subscribe to ALL exception events, regardless of what upper layer requests
    // This matches the retained reactor backends, which always subscribe to POLLERR|POLLHUP|POLLRDHUP.
    // // Use explicit conversion instead of direct bit-or to avoid platform dependency
    // Previous: return mask | EPOLLERR (assumes kReadMask == EPOLLIN)
    // Current: Explicit conversion avoids depending on backend-specific bit layouts.
    std::uint32_t events = 0;
    
    // Map read and accept events to EPOLLIN
    if (runtime::isBitEnabled(mask, runtime::socket::kReadMask | runtime::socket::kAcceptMask))
    {
        events |= EPOLLIN;
    }
    
    // Map write and connect events to EPOLLOUT
    if (runtime::isBitEnabled(mask, runtime::socket::kWriteMask | runtime::socket::kConnectMask))
    {
        events |= EPOLLOUT;
    }
    
    // Force subscription to ALL exception events (see detailed explanation above)
    events |= (EPOLLERR | EPOLLHUP);
#ifdef EPOLLRDHUP
    events |= EPOLLRDHUP;
#endif
    
    return events;
}
