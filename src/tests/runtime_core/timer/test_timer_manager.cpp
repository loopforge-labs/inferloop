// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>
#include <vector>

#include <gtest/gtest.h>

#include "runtime_core/timer/timer_manager.h"

namespace
{
    class MsTimerUnitGuard
    {
    public:
        MsTimerUnitGuard() noexcept
            : previous_(runtime::getMsTimerUnitMs())
        {
        }

        ~MsTimerUnitGuard() noexcept
        {
            runtime::setMsTimerUnitMs(previous_);
        }

    private:
        std::uint32_t previous_;
    };

    class CountingTimerHandler final : public runtime::TimerHandler
    {
    public:
        explicit CountingTimerHandler(std::vector<std::uint32_t>* firedAtTicks = nullptr) noexcept
            : firedAtTicks_(firedAtTicks)
        {
        }

        void OnTimer() noexcept override
        {
            ++fireCount;
            if (firedAtTicks_ != nullptr)
            {
                firedAtTicks_->push_back(currentTick);
            }
        }

        std::uint32_t currentTick{0};
        std::uint32_t fireCount{0};

    private:
        std::vector<std::uint32_t>* firedAtTicks_{nullptr};
    };
}

TEST(TimerManagerTest, InitEmptyAndUseMsTimerFlagsBehave)
{
    runtime::HierarchicalTimerWheel wheel;
    EXPECT_TRUE(wheel.isEmpty());
    EXPECT_FALSE(wheel.isUseMsTimer());

    ASSERT_EQ(wheel.Init(), 0);
    EXPECT_TRUE(wheel.isEmpty());

    wheel.UseMsTimer();
    EXPECT_TRUE(wheel.isUseMsTimer());

    wheel.Exit();
    EXPECT_TRUE(wheel.isEmpty());
}

TEST(TimerManagerTest, OneShotAndPeriodicMsTimersFireAtExpectedTicks)
{
    runtime::HierarchicalTimerWheel wheel;
    ASSERT_EQ(wheel.Init(), 0);

    std::vector<std::uint32_t> oneShotTicks;
    std::vector<std::uint32_t> periodicTicks;
    CountingTimerHandler oneShot(&oneShotTicks);
    CountingTimerHandler periodic(&periodicTicks);

    ASSERT_EQ(wheel.setMsTimer(&oneShot, 3U), 0);
    ASSERT_EQ(wheel.setMsTimer(&periodic, 2U, 2U), 0);
    EXPECT_FALSE(wheel.isEmpty());

    for (std::uint32_t tick = 0; tick < 7U; ++tick)
    {
        oneShot.currentTick = tick;
        periodic.currentTick = tick;
        wheel.Tick();
    }

    EXPECT_EQ(oneShot.fireCount, 1U);
    EXPECT_EQ(oneShotTicks, std::vector<std::uint32_t>({2U}));
    EXPECT_EQ(periodic.fireCount, 3U);
    EXPECT_EQ(periodicTicks, std::vector<std::uint32_t>({1U, 3U, 5U}));
    EXPECT_TRUE(oneShot.isInvalidTimerHandler());
    EXPECT_TRUE(periodic.isValidTimerHandler());

    runtime::HierarchicalTimerWheel::CancelTimer(&periodic);
    EXPECT_TRUE(periodic.isInvalidTimerHandler());
    EXPECT_TRUE(wheel.isEmpty());
    wheel.Exit();
}

TEST(TimerManagerTest, ZeroDelayFiresImmediatelyAndPeriodicZeroDelayReschedules)
{
    runtime::HierarchicalTimerWheel wheel;
    ASSERT_EQ(wheel.Init(), 0);

    CountingTimerHandler immediate;
    ASSERT_EQ(wheel.setMsTimer(&immediate, 0U), 0);
    EXPECT_EQ(immediate.fireCount, 1U);
    EXPECT_TRUE(immediate.isInvalidTimerHandler());

    CountingTimerHandler immediatePeriodic;
    ASSERT_EQ(wheel.setMsTimer(&immediatePeriodic, 0U, 3U), 0);
    EXPECT_EQ(immediatePeriodic.fireCount, 1U);
    EXPECT_TRUE(immediatePeriodic.isValidTimerHandler());

    for (std::uint32_t tick = 0; tick < 3U; ++tick)
    {
        immediatePeriodic.currentTick = tick;
        wheel.Tick();
    }
    EXPECT_EQ(immediatePeriodic.fireCount, 2U);

    immediatePeriodic.CancelTimer();
    wheel.Exit();
}

TEST(TimerManagerTest, ResetAndCancelHandleActiveAndNullTimersSafely)
{
    runtime::HierarchicalTimerWheel wheel;
    ASSERT_EQ(wheel.Init(), 0);

    CountingTimerHandler handler;
    ASSERT_EQ(wheel.setMsTimer(&handler, 5U), 0);
    EXPECT_EQ(wheel.setMsTimer(&handler, 1U), -1);

    ASSERT_EQ(wheel.ResetMsTimer(&handler, 2U, 0U), 0);
    for (std::uint32_t tick = 0; tick < 2U; ++tick)
    {
        wheel.Tick();
    }
    EXPECT_EQ(handler.fireCount, 1U);
    EXPECT_TRUE(handler.isInvalidTimerHandler());

    EXPECT_EQ(wheel.setMsTimer(nullptr, 1U), -1);
    EXPECT_EQ(wheel.ResetMsTimer(nullptr, 1U, 0U), -1);
    runtime::HierarchicalTimerWheel::CancelTimer(&handler);

    wheel.Exit();
}

TEST(TimerManagerTest, LongDelayUsesCycleCounterAndSecondsConversionHonorsMsUnit)
{
    MsTimerUnitGuard unitGuard;
    runtime::setMsTimerUnitMs(250U);

    runtime::HierarchicalTimerWheel wheel;
    ASSERT_EQ(wheel.Init(), 0);
    wheel.UseMsTimer();

    CountingTimerHandler secondsTimer;
    ASSERT_EQ(wheel.setTimer(&secondsTimer, 1U), 0);
    for (std::uint32_t tick = 0; tick < 3U; ++tick)
    {
        wheel.Tick();
    }
    EXPECT_EQ(secondsTimer.fireCount, 0U);
    wheel.Tick();
    EXPECT_EQ(secondsTimer.fireCount, 1U);

    CountingTimerHandler longDelay;
    ASSERT_EQ(wheel.setMsTimer(&longDelay, 65U), 0);
    for (std::uint32_t tick = 0; tick < 64U; ++tick)
    {
        wheel.Tick();
    }
    EXPECT_EQ(longDelay.fireCount, 0U);
    wheel.Tick();
    EXPECT_EQ(longDelay.fireCount, 1U);

    wheel.Exit();
}
