// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/export.h"

namespace runtime
{
    class TimerHandler;

    /**
     * @class TimerHandlerNode
     * @brief Wrapper node for timer handlers in the timer wheel queue.
     *
     * This class wraps a timer handler and provides linked-list pointers
     * for efficient queue management in timer slots.
     */
    class RUNTIME_CORE_EXPORT TimerHandlerNode
    {
    public:
        TimerHandlerNode() noexcept;
        explicit TimerHandlerNode(TimerHandler* timerHandler) noexcept;
        void Reset() noexcept;

        TimerHandler* m_timerHandler;
        TimerHandlerNode* m_prev;
        TimerHandlerNode* m_next;
    };
} // namespace runtime
// end of file
