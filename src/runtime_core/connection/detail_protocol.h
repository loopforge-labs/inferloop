// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

/**
 * @file detail_protocol.h
 * @brief Common detail traits and helpers for protocol implementations
 */
#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/os/os_socket.h"

#if CPP_STANDARD >= 20
#include "runtime_core/timer/timer_handler.h"
#endif

namespace runtime
{
    namespace detail_protocol
    {
#if CPP_STANDARD >= 20
        template <typename T>
        concept AcceptorService =
            requires(T t, runtime::socket::handle_type h)
            {
                { t.OnAccept(h) } -> std::same_as<void>;
            } ||
            requires(T t, runtime::socket::handle_type h)
            {
                { t.OnAcceptSocket(h) } -> std::same_as<void>;
            };

        template <typename T, typename ConnectorBase>
        concept ConnectorService =
            (
                requires(T t, ConnectorBase* c, runtime::socket::handle_type h)
                {
                    { t.OnConnectSucceed(c, h) } -> std::same_as<void>;
                } ||
                requires(T t, ConnectorBase* c, runtime::socket::handle_type h)
                {
                    { t.OnConnectSucceedSocket(c, h) } -> std::same_as<void>;
                }
            ) &&
            requires(T t, ConnectorBase* c, TimerHandler* th, std::uint32_t delay, std::uint32_t interval)
            {
                { t.OnConnectFailed(c) } -> std::same_as<void>;
                { t.setTimer(th, delay, interval) } -> std::convertible_to<std::int32_t>;
                { t.CancelTimer(th) } -> std::same_as<void>;
            };
#endif

        template <typename T>
        inline void DispatchOnAccept(T& service, runtime::socket::handle_type handle) noexcept
        {
#if CPP_STANDARD >= 20
            if constexpr (requires(T t, runtime::socket::handle_type h)
            {
                { t.OnAcceptSocket(h) } -> std::same_as<void>;
            })
            {
                service.OnAcceptSocket(handle);
            }
            else
#endif
            {
                service.OnAccept(handle);
            }
        }

        template <typename T, typename ConnectorBase>
        inline void DispatchOnConnectSucceed(T& service, ConnectorBase* connector, runtime::socket::handle_type handle) noexcept
        {
#if CPP_STANDARD >= 20
            if constexpr (requires(T t, ConnectorBase* c, runtime::socket::handle_type h)
            {
                { t.OnConnectSucceedSocket(c, h) } -> std::same_as<void>;
            })
            {
                service.OnConnectSucceedSocket(connector, handle);
            }
            else
#endif
            {
                service.OnConnectSucceed(connector, handle);
            }
        };
#if CPP_STANDARD < 20
        template <typename T, typename ConnectorBase>
        inline void DispatchOnConnectSucceed(T& service, ConnectorBase* connector, runtime::socket::handle_type handle) noexcept
        {
            service.OnConnectSucceed(connector, handle);
        }

        template <typename T>
        inline void DispatchOnAccept(T& service, runtime::socket::handle_type handle) noexcept
        {
            service.OnAccept(handle);
        }
#endif
    }
} // namespace runtime
