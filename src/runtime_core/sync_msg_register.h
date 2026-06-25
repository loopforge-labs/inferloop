// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <unordered_map>

#include "runtime_core/export.h"
#include "runtime_core/mutex/thread_mutex.h"
#include "runtime_core/event.h"

namespace runtime
{
    class RUNTIME_CORE_EXPORT SyncMessageRegistry
    {
    public:
        class RUNTIME_CORE_EXPORT SyncMessageContext
        {
        public:
            enum class WaitResult
            {
                SUCCESS, // Message processed successfully
                TIMEOUT  // Wait timeout
            };

            void Acquire() noexcept;
            void Release() noexcept;

            [[nodiscard]] WaitResult Wait() noexcept;
            void Signal() noexcept;
            [[nodiscard]] static std::uint32_t getWaitTimeoutSeconds() noexcept;

            [[nodiscard]] bool isProcessed() const noexcept;
            void setProcessedFlag(bool processed) noexcept;

        private:
            static constexpr std::uint32_t K_DEFAULT_WAIT_TIMEOUT_VALUE = 300;
            static constexpr std::uint32_t K_MIN_WAIT_TIMEOUT_VALUE = 1;
            static constexpr std::uint32_t K_MAX_WAIT_TIMEOUT_VALUE = 1800;

            bool m_processed = false;
            RuntimeEvent m_event;
        };

        SyncMessageRegistry() noexcept;
        ~SyncMessageRegistry() noexcept = default;

        /**
         * @brief Register a synchronous message context
         *
         * @param context Reference to context object. Caller MUST ensure:
         *        - Context remains valid until UnregisterSyncMsg() is called
         *        - UnregisterSyncMsg() is called before context destruction
         *        - All operations are exception-free (noexcept guarantee)
         *
         * @return Unique message ID (0 indicates failure)
         *
         * @warning Failure to unregister will cause resource leak
         */
        [[nodiscard]] std::uint32_t RegSyncMsg(SyncMessageContext& context) noexcept;

        std::int32_t UnregisterSyncMsg(std::uint32_t sysID) noexcept;

        void Signal(std::uint32_t sysID, bool processedFlag = true) noexcept;

        static SyncMessageRegistry& Instance() noexcept;

    private:
        using sync_ctrl_msg_type = std::unordered_map<std::uint32_t, SyncMessageContext*>;

        std::uint32_t m_syncMsgID;
        ThreadMutex m_syncMsgRegisterMutex;
        sync_ctrl_msg_type m_syncCtrlMsgMap;
    };

} // namespace runtime
