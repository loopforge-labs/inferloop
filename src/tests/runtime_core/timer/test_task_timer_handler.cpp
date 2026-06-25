// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>

#include <gtest/gtest.h>

#include "runtime_core/timer/task_timer_handler.h"

namespace
{
    class FakeTimerTask
    {
    public:
        void OnTimeout(runtime::TaskTimerHandler<FakeTimerTask>* handler) noexcept
        {
            ++timeoutCalls;
            lastHandler = handler;
        }

        std::int32_t setTimer(runtime::TaskTimerHandler<FakeTimerTask>* handler,
                              const std::uint32_t delay) noexcept
        {
            lastHandler = handler;
            lastDelay = delay;
            lastInterval = 0U;
            return singleShotResult;
        }

        std::int32_t setTimer(runtime::TaskTimerHandler<FakeTimerTask>* handler,
                              const std::uint32_t delay,
                              const std::uint32_t interval) noexcept
        {
            lastHandler = handler;
            lastDelay = delay;
            lastInterval = interval;
            return periodicResult;
        }

        runtime::TaskTimerHandler<FakeTimerTask>* lastHandler{nullptr};
        std::uint32_t lastDelay{0U};
        std::uint32_t lastInterval{0U};
        std::int32_t singleShotResult{0};
        std::int32_t periodicResult{0};
        std::int32_t timeoutCalls{0};
    };
}

TEST(TaskTimerHandlerTest, OnTimerDelegatesBackToOwningTask)
{
    FakeTimerTask task;
    runtime::TaskTimerHandler<FakeTimerTask> handler(task);

    EXPECT_TRUE(handler.isInvalidTimerHandler());
    handler.OnTimer();

    EXPECT_EQ(task.timeoutCalls, 1);
    EXPECT_EQ(task.lastHandler, &handler);
}

TEST(TaskTimerHandlerTest, SetTimerOverloadsForwardArgumentsAndReturnCodes)
{
    FakeTimerTask task;
    runtime::TaskTimerHandler<FakeTimerTask> handler(task);

    task.singleShotResult = 17;
    task.periodicResult = 23;

    EXPECT_EQ(handler.setTimer(50U), 17);
    EXPECT_EQ(task.lastHandler, &handler);
    EXPECT_EQ(task.lastDelay, 50U);
    EXPECT_EQ(task.lastInterval, 0U);

    EXPECT_EQ(handler.setTimer(100U, 25U), 23);
    EXPECT_EQ(task.lastHandler, &handler);
    EXPECT_EQ(task.lastDelay, 100U);
    EXPECT_EQ(task.lastInterval, 25U);
}
