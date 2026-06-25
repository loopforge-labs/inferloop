// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <atomic>
#include <string>

#include "runtime_core/comm_def.h"

#include "runtime_core/export.h"

#include "runtime_core/os/os_def.h"
#include "runtime_core/container/runtime_string.h"

namespace runtime
{
    class RUNTIME_CORE_EXPORT AppManager
    {
    public:
        AppManager() noexcept;
        virtual ~AppManager() noexcept;

        [[nodiscard]] std::int32_t Init(const int argc, char* argv[]) noexcept;
        [[nodiscard]] std::int32_t Exit() noexcept;
        [[nodiscard]] std::int32_t RunLoop() noexcept;
        [[nodiscard]] bool isAppExited() const noexcept;
        [[nodiscard]] bool isAppNotExited() const noexcept;
        void setAppExited() noexcept;
        void setAppExitFlag() noexcept;

        [[nodiscard]] const std::string& getProcessName() const noexcept;
        [[nodiscard]] const std::string& getWorkRoot() const noexcept;

        [[nodiscard]] static AppManager* Instance() noexcept;
        static void Instance(AppManager* appManager) noexcept;

        [[nodiscard]] static std::uint16_t getNodeType() noexcept;
        static void setNodeType(std::uint16_t nodeType) noexcept;
        [[nodiscard]] static std::uint16_t getNodeID() noexcept;
        static void setNodeID(std::uint16_t nodeID) noexcept;

        [[nodiscard]] static std::uint32_t getLogType(const runtime::RuntimeString& logTypeName) noexcept;
        [[nodiscard]] PROT_TYPE getProtType(const runtime::RuntimeString& type) const noexcept;

    protected:
        virtual std::int32_t OnInit() noexcept;
        virtual std::int32_t OnExit() noexcept;
        void OnIdle() noexcept;
        virtual std::int32_t OnParam(const runtime::RuntimeString& option, const runtime::RuntimeString& argument) noexcept;

        static void CloseStandardStreams() noexcept;

    private:
        struct SLifeCycleState
        {
            bool initInProgress{false};
            bool initCommitted{false};
            bool exitStarted{false};
            bool logInitialized{false};
            bool onInitCompleted{false};
            bool dispatcherTasksStarted{false};

            void Reset() noexcept
            {
                *this = {};
            }
        };

        static constexpr time_t kHandleEventsTimeout = 60;

        void RollbackInit() noexcept;
        [[nodiscard]] bool InitShutdownWakeup() noexcept;
        void CleanupShutdownWakeup() noexcept;
        void SignalShutdownWakeup() noexcept;
        [[nodiscard]] bool WaitForShutdownWakeup(std::int32_t timeoutSeconds) noexcept;
        std::int32_t ParseArgs(const int argc, char* argv[]) noexcept;
        std::int32_t InitLog() noexcept;
        void ExitLog() noexcept;
        void DestroyDispatcherTasks() noexcept;

        static std::uint16_t m_nodeType;
        static std::uint16_t m_nodeID;
        std::string m_workRoot;
        std::string m_processName;

        static AppManager* m_appManager;

        std::atomic<bool> m_appRunning{true};
        SLifeCycleState m_lifecycle{};

        runtime::socket::handle_type m_shutdownEventFd{RUNTIME_CORE_INVALID_HANDLE};
    };
} // namespace runtime

#include "runtime_core/app_manager.inl"
