// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

template <typename SERVICE_TYPE, typename SERVICE_HANDLER>
template <typename... Args>
runtime::CIflChannelHandlerServiceBridge<SERVICE_TYPE, SERVICE_HANDLER>::CIflChannelHandlerServiceBridge(
    SERVICE_TYPE& service, [[maybe_unused]] SERVICE_HANDLER* handler, Args&&... args) noexcept
    : SERVICE_TYPE::ServiceHandler(std::forward<Args>(args)...)
    , m_service(service)
{
#ifndef NDEBUG
    static_assert(std::is_base_of<CIflChannelHandlerServiceBridge, SERVICE_HANDLER>::value,
                  "SERVICE_HANDLER must derive from CIflChannelHandlerServiceBridge (CRTP contract)");
    RUNTIME_CORE_ASSERT(handler != nullptr && "CRTP contract violation: handler must not be null");
#endif
}

template <typename SERVICE_TYPE, typename SERVICE_HANDLER>
inline SERVICE_TYPE& runtime::CIflChannelHandlerServiceBridge<SERVICE_TYPE, SERVICE_HANDLER>::getService() noexcept
{
    return m_service;
}

namespace
{
#if CPP_STANDARD >= 20
    template <typename ServiceType, typename HandlerType>
    inline runtime::SMessageParseResult CallServiceOnParseMessage(ServiceType& service,
                                                              char* buffer,
                                                              const std::size_t bufferLen,
                                                              [[maybe_unused]] HandlerType* handler) noexcept
    {
        if constexpr (requires { service.OnParseMessage(buffer, bufferLen, handler); })
        {
            return service.OnParseMessage(buffer, bufferLen, handler);
        }
        else if constexpr (requires { service.OnParseMessage(buffer, bufferLen); })
        {
            return service.OnParseMessage(buffer, bufferLen);
        }
        else
        {
            static_assert(!sizeof(ServiceType), "Service must implement OnParseMessage(buf, len[, handler]) returning runtime::SMessageParseResult");
            return {runtime::PARSE_STATUS::kFailure, 0, nullptr};
        }
    }
#else
    template <typename ServiceType, typename HandlerType>
    inline auto CallServiceOnParseMessageImpl(ServiceType& service, char* buffer, const std::size_t bufferLen, HandlerType* handler, int)
        -> decltype(service.OnParseMessage(buffer, bufferLen, handler))
    {
        return service.OnParseMessage(buffer, bufferLen, handler);
    }

    template <typename ServiceType, typename HandlerType>
    inline auto CallServiceOnParseMessageImpl(ServiceType& service, char* buffer, const std::size_t bufferLen, [[maybe_unused]] HandlerType* /*handler*/, long)
        -> decltype(service.OnParseMessage(buffer, bufferLen))
    {
        return service.OnParseMessage(buffer, bufferLen);
    }

    template <typename ServiceType, typename HandlerType>
    inline runtime::SMessageParseResult CallServiceOnParseMessageImpl([[maybe_unused]] ServiceType&, [[maybe_unused]] char*, [[maybe_unused]] const std::size_t,
                                                                  [[maybe_unused]] HandlerType*, ...)
    {
        static_assert(!sizeof(ServiceType), "Service must implement OnParseMessage(buf, len[, handler]) returning runtime::SMessageParseResult");
        return {runtime::PARSE_STATUS::kFailure, 0, nullptr};
    }

    template <typename ServiceType, typename HandlerType>
    inline runtime::SMessageParseResult CallServiceOnParseMessage(ServiceType& service,
                                                              char* buffer,
                                                              const std::size_t bufferLen,
                                                              HandlerType* handler) noexcept
    {
        return CallServiceOnParseMessageImpl(service, buffer, bufferLen, handler, 0);
    }
#endif

    template <typename ServiceType, typename HandlerType>
    inline auto TryCallOnSendComplete(ServiceType& service, HandlerType* handler, int)
        -> decltype(service.OnSendComplete(handler), void())
    {
        service.OnSendComplete(handler);
    }

    template <typename ServiceType, typename HandlerType>
    inline void TryCallOnSendComplete([[maybe_unused]] ServiceType&, [[maybe_unused]] HandlerType*, ...)
    {
    }

    template <typename ServiceType, typename HandlerType>
    inline auto TryCallOnSendQueueLowWatermark(ServiceType& service, HandlerType* handler, std::size_t queueBytes, int)
        -> decltype(service.OnSendQueueLowWatermark(handler, queueBytes), void())
    {
        service.OnSendQueueLowWatermark(handler, queueBytes);
    }

    template <typename ServiceType, typename HandlerType>
    inline void TryCallOnSendQueueLowWatermark([[maybe_unused]] ServiceType&, [[maybe_unused]] HandlerType*, [[maybe_unused]] std::size_t, ...)
    {
    }

    template <typename ServiceType, typename HandlerType>
    inline auto TryCallOnSendQueueEmpty(ServiceType& service, HandlerType* handler, int)
        -> decltype(service.OnSendQueueEmpty(handler), void())
    {
        service.OnSendQueueEmpty(handler);
    }

    template <typename ServiceType, typename HandlerType>
    inline void TryCallOnSendQueueEmpty([[maybe_unused]] ServiceType&, [[maybe_unused]] HandlerType*, ...)
    {
    }
} // namespace

template <typename SERVICE_TYPE, typename SERVICE_HANDLER>
inline runtime::SMessageParseResult runtime::CIflChannelHandlerServiceBridge<SERVICE_TYPE, SERVICE_HANDLER>::OnParseMessage(char* buffer, const std::size_t bufferLen) noexcept
{
    return CallServiceOnParseMessage(this->getService(), buffer, bufferLen, getSelf());
}

template <typename SERVICE_TYPE, typename SERVICE_HANDLER>
void runtime::CIflChannelHandlerServiceBridge<SERVICE_TYPE, SERVICE_HANDLER>::HandleException() noexcept
{
    this->getService().OnServiceNetworkError(getSelf());
}

template <typename SERVICE_TYPE, typename SERVICE_HANDLER>
void runtime::CIflChannelHandlerServiceBridge<SERVICE_TYPE, SERVICE_HANDLER>::OnSendComplete() noexcept
{
    TryCallOnSendComplete(this->getService(), getSelf(), 0);
}

template <typename SERVICE_TYPE, typename SERVICE_HANDLER>
void runtime::CIflChannelHandlerServiceBridge<SERVICE_TYPE, SERVICE_HANDLER>::OnSendQueueLowWatermark(const std::size_t queueBytes) noexcept
{
    TryCallOnSendQueueLowWatermark(this->getService(), getSelf(), queueBytes, 0);
}

template <typename SERVICE_TYPE, typename SERVICE_HANDLER>
void runtime::CIflChannelHandlerServiceBridge<SERVICE_TYPE, SERVICE_HANDLER>::OnSendQueueEmpty() noexcept
{
    TryCallOnSendQueueEmpty(this->getService(), getSelf(), 0);
}
