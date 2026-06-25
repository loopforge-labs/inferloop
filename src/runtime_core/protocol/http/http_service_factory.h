// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

/**
 * @file http_service_factory.h
 * @brief Minimal service factory abstractions for the HTTP protocol layer.
 *
 * Provides IServiceFactory, ITask, and stub registration functions that
 * replace the previous multi-process service container. In InferLoop's single-process
 * architecture these are thin wrappers; the caller is responsible for lifecycle.
 */

#include <cstdint>
#include <vector>
#include "runtime_core/reactor/service_reactor.h"

namespace runtime
{
    // ------------------------------------------------------------------
    // ITask — minimal task interface.
    // ------------------------------------------------------------------
    class ITask
    {
    public:
        virtual ~ITask() noexcept = default;
        [[nodiscard]] virtual std::uint16_t GetTaskType() const noexcept = 0;

        // Stub: In the legacy runtime this sent a message to the task's reactor.
        // In InferLoop, CDispatcherCenter returns empty lists so this is never called.
        template <typename MSG>
        std::int32_t PostTaskSysMsg(MSG& /*msg*/) noexcept { return 0; }
    };

    // ------------------------------------------------------------------
    // IServiceFactory — factory for creating service instances
    // ------------------------------------------------------------------
    class IServiceFactory
    {
    public:
        virtual ~IServiceFactory() noexcept = default;
        virtual runtime::ServiceReactor* CreateSvc() noexcept = 0;
    };

    // ------------------------------------------------------------------
    // Stub: RegisterAcceptorService
    // In the legacy runtime this would register the service with a global container.
    // In InferLoop the service owns its own reactor; this is a no-op.
    // ------------------------------------------------------------------
    inline std::int32_t RegisterAcceptorService(IServiceFactory* /*factory*/) noexcept
    {
        return 0;
    }

    // ------------------------------------------------------------------
    // Stub: RegisterService
    // ------------------------------------------------------------------
    inline std::int32_t RegisterService(IServiceFactory* /*factory*/,
                                         std::uint16_t /*nTaskType*/ = 0) noexcept
    {
        return 0;
    }

    // ------------------------------------------------------------------
    // Stub: CDispatcherCenter
    // Used by CServerHttpDispatcher to locate other dispatcher instances.
    // In InferLoop we use a simple singleton list instead.
    // ------------------------------------------------------------------
    class CDispatcherCenter
    {
    public:
        static CDispatcherCenter& Instance() noexcept
        {
            static CDispatcherCenter inst;
            return inst;
        }

        void GetSdpTaskListByType(std::vector<ITask*>& out, std::uint16_t /*type*/) noexcept
        {
            out.clear();
        }
    };

} // namespace runtime
