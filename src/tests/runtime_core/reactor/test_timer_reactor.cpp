// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "runtime_core/reactor/reactor_handler.h"
#include "runtime_core/reactor/timer_reactor.h"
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
        void OnTimer() noexcept override
        {
            ++fireCount;
        }

        std::uint32_t fireCount{0};
    };

    struct FakeTimerBase
    {
        struct TimerReactorHandler : public runtime::ReactorHandler
        {
            explicit TimerReactorHandler(FakeTimerBase& reactor) noexcept
                : owner(reactor)
            {
            }

            ~TimerReactorHandler() noexcept override = default;

            virtual void OnTimeout() noexcept = 0;

            int RegisterTimerHandler() noexcept
            {
                owner.events.push_back("register");
                return owner.registerResult;
            }

            int UnregisterTimerHandler() noexcept
            {
                owner.events.push_back("unregister");
                return owner.unregisterResult;
            }

            runtime::socket::handle_type CreateTimerHandle(std::uint32_t precisionMillis) noexcept
            {
                owner.events.push_back("open");
                owner.lastPrecision = precisionMillis;
                if (owner.createHandleFails)
                {
                    return RUNTIME_CORE_INVALID_HANDLE;
                }
                return owner.nextHandle++;
            }

            void CloseTimerHandle(runtime::socket::handle_type handle) noexcept
            {
                owner.events.push_back("close");
                owner.closedHandles.push_back(handle);
            }

            FakeTimerBase& owner;
        };

        virtual ~FakeTimerBase() noexcept = default;

        virtual int OnInit() noexcept
        {
            events.push_back("base_on_init");
            return onInitResult;
        }

        virtual int OnExit() noexcept
        {
            events.push_back("base_on_exit");
            return onExitResult;
        }

        std::vector<std::string> events;
        std::vector<int> closedHandles;
        std::uint32_t lastPrecision{0};
        int nextHandle{100};
        int onInitResult{0};
        int onExitResult{0};
        int registerResult{0};
        int unregisterResult{0};
        bool createHandleFails{false};
    };

    class TestTimerReactor final : public runtime::TimerReactor<FakeTimerBase>
    {
    public:
        int CallOnInit() noexcept
        {
            return this->OnInit();
        }

        int CallOnExit() noexcept
        {
            return this->OnExit();
        }
    };
}

TEST(TimerReactorTest, OnInitAndOnExitUseExpectedLifecycleOrder)
{
    TestTimerReactor reactor;

    ASSERT_EQ(reactor.CallOnInit(), 0);
    EXPECT_EQ(reactor.events,
              (std::vector<std::string>{"base_on_init", "open", "register"}));
    EXPECT_EQ(reactor.lastPrecision, 0U);

    ASSERT_EQ(reactor.CallOnExit(), 0);
    EXPECT_EQ(reactor.events,
              (std::vector<std::string>{"base_on_init", "open", "register",
                                        "unregister", "close", "base_on_exit"}));
    ASSERT_EQ(reactor.closedHandles.size(), 1U);
    EXPECT_EQ(reactor.closedHandles.front(), 100);
}

TEST(TimerReactorTest, UseMsTimerBeforeInitRequestsNonZeroPrecision)
{
    MsTimerUnitGuard guard;
    TestTimerReactor reactor;

    reactor.UseMsTimer();
    ASSERT_EQ(reactor.CallOnInit(), 0);
    EXPECT_GT(reactor.lastPrecision, 0U);

    ASSERT_EQ(reactor.CallOnExit(), 0);
}

TEST(TimerReactorTest, OnInitReturnsRegisterFailureAfterOpeningHandler)
{
    TestTimerReactor reactor;
    reactor.registerResult = -1;

    EXPECT_EQ(reactor.CallOnInit(), -1);
    EXPECT_EQ(reactor.events,
              (std::vector<std::string>{"base_on_init", "open", "register"}));

    ASSERT_EQ(reactor.CallOnExit(), 0);
}

TEST(TimerReactorTest, OnTimeoutAdvancesTimerWheelManagedByReactor)
{
    TestTimerReactor reactor;
    ASSERT_EQ(reactor.CallOnInit(), 0);

    CountingTimerHandler handler;
    ASSERT_EQ(reactor.setMsTimer(&handler, 2U), 0);

    reactor.OnTimeout();
    EXPECT_EQ(handler.fireCount, 0U);
    reactor.OnTimeout();
    EXPECT_EQ(handler.fireCount, 1U);

    reactor.CallOnExit();
}
