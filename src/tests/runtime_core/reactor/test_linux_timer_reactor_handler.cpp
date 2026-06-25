// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <chrono>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "runtime_core/reactor/linux_timer_reactor_handler.h"
#include "runtime_core/reactor/reactor_handler.h"

namespace
{
    struct FakeReactor
    {
        struct ServiceHandler : public runtime::ReactorHandler
        {
            using runtime::ReactorHandler::ReactorHandler;
            virtual void HandleInput() noexcept = 0;
            virtual void HandleOutput() noexcept = 0;
            virtual void HandleException() noexcept = 0;
        };

        int RegisterHandler(ServiceHandler* handler, runtime::socket::react_mask_t mask) noexcept
        {
            lastRegistered = handler;
            lastRegisterMask = mask;
            return 0;
        }

        int UnregisterHandler(ServiceHandler* handler, runtime::socket::react_mask_t mask) noexcept
        {
            lastUnregistered = handler;
            lastUnregisterMask = mask;
            return 0;
        }

        ServiceHandler* lastRegistered{nullptr};
        ServiceHandler* lastUnregistered{nullptr};
        runtime::socket::react_mask_t lastRegisterMask{runtime::socket::kNullMask};
        runtime::socket::react_mask_t lastUnregisterMask{runtime::socket::kNullMask};
    };

    class TestLinuxTimerHandler final : public runtime::LinuxTimerReactorHandler<FakeReactor>
    {
    public:
        explicit TestLinuxTimerHandler(FakeReactor& reactor) noexcept
            : runtime::LinuxTimerReactorHandler<FakeReactor>(reactor)
        {
        }

        ~TestLinuxTimerHandler() noexcept override
        {
            this->setHandle(RUNTIME_CORE_INVALID_HANDLE);
        }

        void OnTimeout() noexcept override
        {
            ++timeoutCount;
        }

        runtime::socket::handle_type OpenTimer(std::uint32_t precisionMillis) noexcept
        {
            return this->CreateTimerHandle(precisionMillis);
        }

        void CloseTimer(runtime::socket::handle_type handle) noexcept
        {
            this->CloseTimerHandle(handle);
        }

        std::uint32_t timeoutCount{0};
    };
}

TEST(LinuxTimerReactorHandlerTest, RegisterAndUnregisterUseExpectedMasks)
{
    FakeReactor reactor;
    TestLinuxTimerHandler handler(reactor);

    EXPECT_EQ(handler.RegisterTimerHandler(), 0);
    EXPECT_EQ(reactor.lastRegistered, &handler);
    EXPECT_EQ(reactor.lastRegisterMask, runtime::socket::kReadMask);

    EXPECT_EQ(handler.UnregisterTimerHandler(), 0);
    EXPECT_EQ(reactor.lastUnregistered, &handler);
    EXPECT_EQ(reactor.lastUnregisterMask, runtime::socket::kAllEventsMask);
}

TEST(LinuxTimerReactorHandlerTest, HandleInputConsumesTimerfdExpirations)
{
    FakeReactor reactor;
    TestLinuxTimerHandler handler(reactor);

    const auto fd = handler.OpenTimer(10U);
    ASSERT_NE(fd, RUNTIME_CORE_INVALID_HANDLE);
    handler.setHandle(fd);

    std::this_thread::sleep_for(std::chrono::milliseconds(35));
    handler.HandleInput();
    EXPECT_GE(handler.timeoutCount, 1U);

    handler.closeHandle();
}

TEST(LinuxTimerReactorHandlerTest, OutputExceptionAndInvalidInputPathsAreSafe)
{
    FakeReactor reactor;
    TestLinuxTimerHandler handler(reactor);

    handler.HandleOutput();
    handler.HandleException();
    handler.HandleInput();
    EXPECT_EQ(handler.timeoutCount, 0U);
}

TEST(LinuxTimerReactorHandlerTest, CreateAndCloseTimerHandleSupportDefaultPrecision)
{
    FakeReactor reactor;
    TestLinuxTimerHandler handler(reactor);

    const auto fd = handler.OpenTimer(0U);
    ASSERT_NE(fd, RUNTIME_CORE_INVALID_HANDLE);
    handler.CloseTimer(fd);
}
