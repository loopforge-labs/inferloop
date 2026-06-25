// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>
#include <new>
#include <vector>

#include <gtest/gtest.h>

#include "runtime_core/reactor/reactor_handler.h"
#include "runtime_core/reactor/message_reactor.h"
#include "runtime_core/task_interface.h"

namespace
{
    struct FakeNotifier
    {
        int Open() noexcept
        {
            if (handle == RUNTIME_CORE_INVALID_HANDLE)
            {
                handle = nextHandle++;
            }
            ++openCount;
            return 0;
        }

        void Close() noexcept
        {
            handle = RUNTIME_CORE_INVALID_HANDLE;
            ++closeCount;
        }

        void Notify() noexcept
        {
            ++notifyCount;
        }

        void Recv() noexcept
        {
            ++recvCount;
        }

        runtime::socket::handle_type getHandle() const noexcept
        {
            return handle;
        }

        inline static int nextHandle = 1000;
        int handle{RUNTIME_CORE_INVALID_HANDLE};
        int openCount{0};
        int closeCount{0};
        int notifyCount{0};
        int recvCount{0};
    };

    struct FakeMessageBase : public runtime::TaskInterface
    {
        using MessagePtr = runtime::Message*;
        using NotifierType = FakeNotifier;

        FakeMessageBase() noexcept
        {
            this->setTaskType(17U);
            this->setTaskID(23U);
        }

        struct ChannelHandler : public runtime::ReactorHandler
        {
            ChannelHandler() noexcept = default;

            explicit ChannelHandler(runtime::socket::handle_type handle) noexcept
                : runtime::ReactorHandler(handle)
            {
            }

            ~ChannelHandler() noexcept override
            {
                ++deletedCount;
            }

            virtual void HandleInput() noexcept = 0;
            virtual void HandleOutput() noexcept = 0;
            virtual void HandleException() noexcept = 0;

            template <typename Reactor>
            int RegisterPipeHandler(Reactor& reactor) noexcept
            {
                reactor.registeredHandles.push_back(this->getHandle());
                ++reactor.registerPipeCalls;
                return reactor.registerPipeResult;
            }

            template <typename Reactor>
            int UnregisterPipeHandler(Reactor& reactor) noexcept
            {
                reactor.unregisteredHandles.push_back(this->getHandle());
                ++reactor.unregisterPipeCalls;
                return reactor.unregisterPipeResult;
            }

            inline static int deletedCount = 0;
        };

        virtual ~FakeMessageBase() noexcept = default;

        int Init() noexcept override
        {
            ++initCalls;
            return initResult;
        }

        runtime::RES_TYPE Exit([[maybe_unused]] runtime::EXIT_TASK_PARAM param) noexcept override
        {
            return runtime::RES_TYPE::kTaskType;
        }

        std::int32_t PostMsg([[maybe_unused]] runtime::Message* message) noexcept override
        {
            return -1;
        }

        virtual int OnInit() noexcept
        {
            ++baseOnInitCalls;
            return onInitResult;
        }

        virtual int OnExit() noexcept
        {
            ++baseOnExitCalls;
            return onExitResult;
        }

        void processMessage(MessagePtr message) noexcept
        {
            processedTypes.push_back(message == nullptr ? 0U : message->getMsgType());
        }

        std::vector<std::uint16_t> processedTypes;
        std::vector<int> registeredHandles;
        std::vector<int> unregisteredHandles;
        int initCalls{0};
        int baseOnInitCalls{0};
        int baseOnExitCalls{0};
        int initResult{0};
        int onInitResult{0};
        int onExitResult{0};
        int registerPipeCalls{0};
        int unregisterPipeCalls{0};
        int registerPipeResult{0};
        int unregisterPipeResult{0};
    };

    class TestMessageReactor final : public runtime::MessageReactor<FakeMessageBase>
    {
    public:
        using DirectChannelHandler =
            typename runtime::MessageReactor<FakeMessageBase>::template ChannelServiceHandler<TestMessageReactor>;

        int CallOnInit() noexcept
        {
            return this->OnInit();
        }

        int CallOnExit() noexcept
        {
            return this->OnExit();
        }

        runtime::socket::handle_type channelHandle() const noexcept
        {
            return this->getChannelHandler();
        }

        DirectChannelHandler* MakeDirectChannelHandler() noexcept
        {
            return new (std::nothrow) DirectChannelHandler(this->channelHandle(), *this, *this);
        }

        void OnIdle() noexcept
        {
            ++idleCalls;
        }

        typename FakeMessageBase::ChannelHandler* AllocateChannelServiceHandler() noexcept override
        {
            if (failChannelHandlerAllocation)
            {
                return nullptr;
            }
            return this->MakeDirectChannelHandler();
        }

        int idleCalls{0};
        bool failChannelHandlerAllocation{false};
    };
}

TEST(MessageReactorTest, InitFailureClosesChannelAndReturnsError)
{
    TestMessageReactor reactor;
    reactor.initResult = -1;

    EXPECT_EQ(reactor.Init(), -1);
    EXPECT_EQ(reactor.initCalls, 1);
    EXPECT_EQ(reactor.channelHandle(), RUNTIME_CORE_INVALID_HANDLE);
}

TEST(MessageReactorTest, OnInitRegistersPipeHandlerAndOnExitUnregistersIt)
{
    TestMessageReactor reactor;
    FakeMessageBase::ChannelHandler::deletedCount = 0;

    ASSERT_EQ(reactor.Init(), 0);
    const auto channelHandle = reactor.channelHandle();
    ASSERT_NE(channelHandle, RUNTIME_CORE_INVALID_HANDLE);

    ASSERT_EQ(reactor.CallOnInit(), 0);
    EXPECT_EQ(reactor.baseOnInitCalls, 1);
    EXPECT_EQ(reactor.registerPipeCalls, 1);
    EXPECT_EQ(reactor.registeredHandles, std::vector<int>({channelHandle}));

    ASSERT_EQ(reactor.CallOnExit(), 0);
    EXPECT_EQ(reactor.baseOnExitCalls, 1);
    EXPECT_EQ(reactor.unregisterPipeCalls, 1);
    EXPECT_EQ(reactor.unregisteredHandles, std::vector<int>({channelHandle}));
    EXPECT_EQ(reactor.channelHandle(), RUNTIME_CORE_INVALID_HANDLE);
    EXPECT_EQ(FakeMessageBase::ChannelHandler::deletedCount, 1);
}

TEST(MessageReactorTest, OnInitFailsWhenChannelHandlerCannotBeAllocated)
{
    TestMessageReactor reactor;
    reactor.failChannelHandlerAllocation = true;

    ASSERT_EQ(reactor.Init(), 0);
    EXPECT_EQ(reactor.CallOnInit(), -1);
    EXPECT_EQ(reactor.registerPipeCalls, 0);

    ASSERT_EQ(reactor.CallOnExit(), 0);
}

TEST(MessageReactorTest, ChannelServiceHandlerProcessesQueuedMessagesAndCallsOnIdle)
{
    TestMessageReactor reactor;
    ASSERT_EQ(reactor.Init(), 0);

    auto* handler = reactor.MakeDirectChannelHandler();
    ASSERT_NE(handler, nullptr);

    auto* first = runtime::newMessage(0U);
    auto* second = runtime::newMessage(0U);
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);
    first->setMsgType(101U);
    second->setMsgType(202U);

    ASSERT_EQ(reactor.PostMsg(first), 0);
    ASSERT_EQ(reactor.PostMsg(second), 0);

    handler->HandleInput();

    EXPECT_EQ(reactor.processedTypes, (std::vector<std::uint16_t>{101U, 202U}));
    EXPECT_EQ(reactor.idleCalls, 1);

    handler->setHandle(RUNTIME_CORE_INVALID_HANDLE);
    delete handler;
    reactor.CallOnExit();
}

TEST(MessageReactorTest, ProcessMessageForwardsRegularAndStopMessagesToBase)
{
    TestMessageReactor reactor;

    auto* normal = runtime::newMessage(0U);
    auto* stop = runtime::newMessage(0U);
    ASSERT_NE(normal, nullptr);
    ASSERT_NE(stop, nullptr);

    normal->setMsgType(321U);
    stop->setMsgType(runtime::StopServiceMessage::MSG_TYPE);

    reactor.processMessage(normal);
    reactor.processMessage(stop);
    reactor.processMessage(nullptr);

    EXPECT_EQ(reactor.processedTypes,
              (std::vector<std::uint16_t>{321U, runtime::StopServiceMessage::MSG_TYPE}));

    runtime::deleteMessage(normal);
    runtime::deleteMessage(stop);
}
