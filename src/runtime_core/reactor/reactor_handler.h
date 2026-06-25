// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/export.h"


#include "runtime_core/os/os_socket.h"

namespace runtime
{
    /**
     * @brief Object-oriented wrapper for system handles (typically sockets)
     *
     * ReactorHandler provides an abstract base class for all handlers that can be
     * registered with a reactor. It encapsulates:
     * - A system handle (socket, pipe, etc.)
     * - Event mask flags indicating which events to monitor
     * - Interface for handling reactor lifecycle events
     *
     * This class enables the reactor pattern by providing a consistent interface
     * for the reactor to interact with different types of I/O resources.
     *
     * Derived classes should implement additional event handlers like 
     * HandleInput(), HandleOutput(), HandleException(), etc.
     */
    class RUNTIME_CORE_EXPORT ReactorHandler
    {
    public:
        ReactorHandler() noexcept;
        explicit ReactorHandler(runtime::socket::handle_type handle) noexcept;
        explicit ReactorHandler(runtime::socket::SocketView socket) noexcept;
        virtual ~ReactorHandler() noexcept;

        /**
         * @brief Gets the current event mask for this handler
         *
         * @return Bit mask indicating which events are currently being monitored
         */
        [[nodiscard]] runtime::socket::react_mask_t getServiceMask() const noexcept;

        /**
         * @brief Adds event types to the handler's event mask
         *
         * @param mask Bit mask of events to add to current mask
         * @return Updated event mask after adding the specified events
         */
        runtime::socket::react_mask_t setServiceMask(runtime::socket::react_mask_t mask) noexcept;

        /**
         * @brief Removes event types from the handler's event mask
         *
         * @param mask Bit mask of events to remove from current mask
         * @return Updated event mask after removing the specified events
         */
        runtime::socket::react_mask_t clearServiceMask(runtime::socket::react_mask_t mask) noexcept;

        /**
         * @brief Resets the event mask to empty (no events)
         *
         * Used when completely unregistering a handler from a reactor.
         */
        void resetServiceMask() noexcept;

        [[nodiscard]] runtime::socket::handle_type getHandle() const noexcept;
        [[nodiscard]] runtime::socket::handle_type nativeHandle() const noexcept;
        [[nodiscard]] runtime::socket::SocketView getSocketView() const noexcept;
        [[nodiscard]] runtime::socket::handle_type releaseSocket() noexcept;
        void adoptSocket(runtime::socket::handle_type handle,
                         runtime::socket::CloseMode mode = runtime::socket::CloseMode::Immediate) noexcept;
        void resetSocket(runtime::socket::handle_type handle = RUNTIME_CORE_INVALID_HANDLE, runtime::socket::CloseMode mode = runtime::socket::CloseMode::Immediate) noexcept;
        void setCloseMode(runtime::socket::CloseMode mode) noexcept;
        [[nodiscard]] runtime::socket::CloseMode getCloseMode() const noexcept;
        void setHandle(runtime::socket::handle_type handle) noexcept;
        void setHandle(runtime::socket::SocketView socket) noexcept;

        /**
         * @brief Safely closes the managed handle and resets to invalid
         *
         * @return 0 on success, error code on failure
         */
        void closeHandle(runtime::socket::CloseMode mode = runtime::socket::CloseMode::Immediate) noexcept;

        /**
         * @brief Checks if this handler has a valid system handle
         *
         * @return true if handle is valid, false otherwise
         */
        [[nodiscard]] bool hasValidHandle() const noexcept;

    private:
        runtime::socket::react_mask_t m_mask;
        runtime::socket::handle_type m_handle;
        runtime::socket::CloseMode m_closeMode{runtime::socket::CloseMode::Immediate};
    };
} // namespace runtime
#include "runtime_core/reactor/reactor_handler.inl"
