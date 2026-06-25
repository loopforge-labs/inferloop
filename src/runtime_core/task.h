// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/export.h"

#include "runtime_core/thread_manager.h"
#include "runtime_core/task_interface.h"
#include "runtime_core/system_messages.h"
#include "runtime_core/message_encoding/serialization_codec.h"
#include "runtime_core/timer/timer_handler.h"

namespace runtime
{
    class RUNTIME_CORE_EXPORT Task : public TaskInterface
    {
    public:
        static constexpr std::uint32_t kDelayDeleteTime = 2;

        Task() noexcept;
        ~Task() noexcept override;

        std::int32_t Init() noexcept override;

        RES_TYPE Exit(EXIT_TASK_PARAM param) noexcept override;

        static void setAffinity() noexcept;

        [[nodiscard]] inline void* Malloc(std::size_t size) noexcept;
        inline void Free(void* p, std::size_t size) noexcept;

        template <typename T, typename... Args>
        [[nodiscard]] inline T* Allocate(Args&&... args) noexcept;

        template <typename T>
        inline void Deallocate(T* p) noexcept;

        using MessagePtr = runtime::Message*;

        void processMessage(MessagePtr message) noexcept;

    protected:
        virtual std::int32_t OnInit() noexcept;
        virtual std::int32_t OnExit() noexcept;
        virtual void OnRun() noexcept = 0;

        [[nodiscard]] inline bool isKeepRunning() const noexcept;
    private:
        void setThreadName() noexcept;

        void onMessage(const StopServiceMessage& msg, const Message* message) noexcept;
        void onMessage(const ExitServiceMessage& msg, Message* message) noexcept;
        void onMessage(const GarbageReclaimMessage& msg, const Message* message) noexcept;

        static void ThreadFunction(void* arg) noexcept;

        bool m_keepRunning;
        ThreadManager::ThreadHandle m_hThread;

    };
} // namespace runtime
#include "runtime_core/task.inl"
