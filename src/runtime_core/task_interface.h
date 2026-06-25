// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/export.h"

#include "runtime_core/log.h"
#include "runtime_core/message.h"

namespace runtime
{
    class RUNTIME_CORE_EXPORT TaskInterface
    {
    public:
        virtual ~TaskInterface() noexcept;

        virtual std::int32_t Init() noexcept = 0;
        virtual runtime::RES_TYPE Exit(EXIT_TASK_PARAM param) noexcept = 0;

        virtual std::int32_t PostMsg(Message* message) noexcept = 0;

        void setTaskType(std::uint16_t type) noexcept;
        void setTaskID(std::uint16_t id) noexcept;

        [[nodiscard]] std::uint16_t getTaskType() const noexcept;
        [[nodiscard]] std::uint16_t getTaskID() const noexcept;

        template <typename T>
        [[nodiscard]] std::int32_t PostTaskMsg(T& t) noexcept;

        template <typename T>
        [[nodiscard]] std::int32_t PostTaskSysMsg(T& t) noexcept;

    private:
        std::uint16_t m_type = kInvalidType;
        std::uint16_t m_id = kInvalidId;
    };
} // namespace runtime

#include "runtime_core/task_interface.inl"
