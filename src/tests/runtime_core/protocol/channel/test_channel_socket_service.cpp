// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstring>
#include <string>
#include <sys/socket.h>
#include <unistd.h>

#include <gtest/gtest.h>

#define private public
#include "runtime_core/protocol/channel/channel_socket_service.h"
#undef private

#include "runtime_core/allocator.h"

namespace
{
    struct FakeMessage
    {
        std::string payload;
    };

    struct BrokenMessage
    {
        std::size_t requiredSize{0U};
    };

    template <typename MESSAGE_TYPE_PARAM>
    class ResizingEncoder
    {
    public:
        static std::size_t EncodeMsg(char* buffer, const std::size_t len, const MESSAGE_TYPE_PARAM& msg) noexcept
        {
            ++callCount;
            if (buffer == nullptr || len < msg.payload.size())
            {
                return msg.payload.size();
            }

            std::memcpy(buffer, msg.payload.data(), msg.payload.size());
            return msg.payload.size();
        }

        static inline int callCount = 0;
    };

    template <typename MESSAGE_TYPE_PARAM>
    class BrokenEncoder
    {
    public:
        static std::size_t EncodeMsg(char*, const std::size_t len, const MESSAGE_TYPE_PARAM& msg) noexcept
        {
            ++callCount;
            return (len < msg.requiredSize) ? msg.requiredSize : (msg.requiredSize + 1U);
        }

        static inline int callCount = 0;
    };

    struct FakeBufferedHandler
    {
        runtime::SEND_STATUS SendHandlerMessage(const char* buffer, const std::size_t len) noexcept
        {
            ++sendCalls;
            lastPayload.assign(buffer, buffer + len);
            lastSize = len;
            return result;
        }

        runtime::SEND_STATUS result{runtime::SEND_STATUS::kSucceed};
        std::string lastPayload;
        std::size_t lastSize{0U};
        int sendCalls{0};
    };

    struct FakeSocketHandler
    {
        [[nodiscard]] runtime::socket::SocketView getSocketView() const noexcept
        {
            return runtime::socket::SocketView(fd);
        }

        runtime::socket::handle_type fd{RUNTIME_CORE_INVALID_HANDLE};
    };

    class TestChannelSocketService final : public runtime::ChannelSocketService
    {
    public:
        ChannelHandler* AllocateChannelServiceHandler() noexcept override
        {
            return nullptr;
        }

        template <typename MESSAGE_TYPE, template <typename> class MESSAGE_ENCODER_TYPE, typename HANDLER_TYPE>
        [[nodiscard]] runtime::SEND_STATUS SendBuffered(MESSAGE_TYPE& msg, HANDLER_TYPE* handler) noexcept
        {
            return SendChannelMsg<TestChannelSocketService, MESSAGE_TYPE, MESSAGE_ENCODER_TYPE>(msg, handler);
        }

        template <typename MESSAGE_TYPE, template <typename> class MESSAGE_ENCODER_TYPE, typename HANDLER_TYPE>
        [[nodiscard]] runtime::SEND_STATUS SendDirect(MESSAGE_TYPE& msg, HANDLER_TYPE* handler) noexcept
        {
            return SendChannelMsg_n<TestChannelSocketService, MESSAGE_TYPE, MESSAGE_ENCODER_TYPE>(msg, handler);
        }

        void ResetBuffer() noexcept
        {
            if (m_msgBuffer != nullptr)
            {
                RUNTIME_CORE_SIZE_FREE(m_msgBuffer, m_msgBufferLen);
                m_msgBuffer = nullptr;
                m_msgBufferLen = 0U;
            }
        }

        ~TestChannelSocketService() noexcept override
        {
            ResetBuffer();
        }
    };

    void CloseFdIfValid(const int fd) noexcept
    {
        if (fd != RUNTIME_CORE_INVALID_HANDLE)
        {
            (void)::close(fd);
        }
    }
} // namespace

TEST(ChannelSocketServiceTest, EnsureBufferSizeReusesExistingBufferAndGrowsWhenNeeded)
{
    TestChannelSocketService service;

    char* first = service.EnsureBufferSize(8U);
    ASSERT_NE(first, nullptr);
    EXPECT_EQ(service.getMsgBufferLen(), 8U);

    char* reused = service.EnsureBufferSize(4U);
    EXPECT_EQ(reused, first);
    EXPECT_EQ(service.getMsgBufferLen(), 8U);

    char* grown = service.EnsureBufferSize(32U);
    ASSERT_NE(grown, nullptr);
    EXPECT_EQ(service.getMsgBufferLen(), 32U);
}

TEST(ChannelSocketServiceTest, SendChannelMsgRetriesEncodingAfterResizeAndPropagatesHandlerStatus)
{
    ResizingEncoder<FakeMessage>::callCount = 0;

    TestChannelSocketService service;
    FakeBufferedHandler handler;
    handler.result = runtime::SEND_STATUS::kFull;
    FakeMessage msg{"channel-payload"};

    const auto sendStatus = service.SendBuffered<FakeMessage, ResizingEncoder>(msg, &handler);
    EXPECT_EQ(sendStatus, runtime::SEND_STATUS::kFull);
    EXPECT_EQ(ResizingEncoder<FakeMessage>::callCount, 2);
    EXPECT_EQ(service.getMsgBufferLen(), msg.payload.size());
    EXPECT_EQ(handler.sendCalls, 1);
    EXPECT_EQ(handler.lastSize, msg.payload.size());
    EXPECT_EQ(handler.lastPayload, msg.payload);
}

TEST(ChannelSocketServiceTest, SendChannelMsgReturnsEncodeFailedWhenEncodedSizeRemainsInvalid)
{
    BrokenEncoder<BrokenMessage>::callCount = 0;

    TestChannelSocketService service;
    FakeBufferedHandler handler;
    BrokenMessage msg{12U};

    const auto sendStatus = service.SendBuffered<BrokenMessage, BrokenEncoder>(msg, &handler);
    EXPECT_EQ(sendStatus, runtime::SEND_STATUS::kEncodeFailed);
    EXPECT_EQ(BrokenEncoder<BrokenMessage>::callCount, 2);
    EXPECT_EQ(service.getMsgBufferLen(), 12U);
    EXPECT_EQ(handler.sendCalls, 0);
}

TEST(ChannelSocketServiceTest, SendChannelMsgNWritesEncodedPayloadToSocket)
{
    ResizingEncoder<FakeMessage>::callCount = 0;

    int sockets[2] = {RUNTIME_CORE_INVALID_HANDLE, RUNTIME_CORE_INVALID_HANDLE};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM, 0, sockets), 0);

    TestChannelSocketService service;
    FakeSocketHandler handler;
    handler.fd = sockets[0];
    FakeMessage msg{"direct-send"};

    const auto sendStatus = service.SendDirect<FakeMessage, ResizingEncoder>(msg, &handler);
    EXPECT_EQ(sendStatus, runtime::SEND_STATUS::kSucceed);
    EXPECT_EQ(ResizingEncoder<FakeMessage>::callCount, 2);

    char peerBuffer[64] = {};
    ASSERT_EQ(::read(sockets[1], peerBuffer, sizeof(peerBuffer)),
              static_cast<ssize_t>(msg.payload.size()));
    EXPECT_EQ(std::string(peerBuffer, msg.payload.size()), msg.payload);

    CloseFdIfValid(sockets[0]);
    CloseFdIfValid(sockets[1]);
}

TEST(ChannelSocketServiceTest, SendChannelMsgNReturnsEncodeFailedForInvalidSocket)
{
    ResizingEncoder<FakeMessage>::callCount = 0;

    TestChannelSocketService service;
    FakeSocketHandler handler;
    FakeMessage msg{"socket-fail"};

    const auto sendStatus = service.SendDirect<FakeMessage, ResizingEncoder>(msg, &handler);
    EXPECT_EQ(sendStatus, runtime::SEND_STATUS::kEncodeFailed);
    EXPECT_EQ(ResizingEncoder<FakeMessage>::callCount, 2);
}
