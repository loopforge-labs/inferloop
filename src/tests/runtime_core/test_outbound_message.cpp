// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <memory>
#include <string_view>
#include <type_traits>

#include <gtest/gtest.h>

#include "runtime_core/message_encoding/serialization_codec.h"
#include "runtime_core/outbound_message.h"

namespace
{
    struct TestPayload
    {
        static constexpr std::uint16_t MSG_TYPE = 0x4401U;

        std::uint16_t m_code = 0;
        std::uint32_t m_value = 0;

        void getSerializedSize(std::size_t& size) noexcept
        {
            runtime::getSerializedSize(size, m_code);
            runtime::getSerializedSize(size, m_value);
        }

        template <typename ENCODER_TYPE>
        void encodeValue(char*& buf) noexcept
        {
            runtime::encodeValue<ENCODER_TYPE>(buf, m_code);
            runtime::encodeValue<ENCODER_TYPE>(buf, m_value);
        }

        template <typename DECODER_TYPE>
        std::int32_t decodeValue(runtime::DecodeContext& cxt) noexcept
        {
            if (runtime::decodeValue<DECODER_TYPE>(m_code, cxt) != 0) { return -1; }
            return runtime::decodeValue<DECODER_TYPE>(m_value, cxt);
        }

        template <typename DECODER_TYPE>
        std::int32_t destroyValue(runtime::DecodeContext& cxt) noexcept
        {
            if (runtime::destroyValue<DECODER_TYPE>(m_code, cxt) != 0) { return -1; }
            return runtime::destroyValue<DECODER_TYPE>(m_value, cxt);
        }
    };

    struct SyncTestPayload : public TestPayload
    {
        static constexpr std::uint16_t MSG_TYPE = 0x4402U;

        std::uint32_t m_sysID = 0;

        void getSerializedSize(std::size_t& size) noexcept
        {
            TestPayload::getSerializedSize(size);
            runtime::getSerializedSize(size, m_sysID);
        }

        template <typename ENCODER_TYPE>
        void encodeValue(char*& buf) noexcept
        {
            TestPayload::template encodeValue<ENCODER_TYPE>(buf);
            runtime::encodeValue<ENCODER_TYPE>(buf, m_sysID);
        }

        template <typename DECODER_TYPE>
        std::int32_t decodeValue(runtime::DecodeContext& cxt) noexcept
        {
            if (TestPayload::template decodeValue<DECODER_TYPE>(cxt) != 0) { return -1; }
            return runtime::decodeValue<DECODER_TYPE>(m_sysID, cxt);
        }

        template <typename DECODER_TYPE>
        std::int32_t destroyValue(runtime::DecodeContext& cxt) noexcept
        {
            if (TestPayload::template destroyValue<DECODER_TYPE>(cxt) != 0) { return -1; }
            return runtime::destroyValue<DECODER_TYPE>(m_sysID, cxt);
        }
    };

    struct MessageDeleter
    {
        void operator()(runtime::Message* message) const noexcept
        {
            runtime::deleteMessage(message);
        }
    };
}

TEST(OutboundMessageTest, SyncIdTraitDetectsSupportedPayloads)
{
    static_assert(!runtime::detail::hasSyncMsgID<TestPayload>::value);
    static_assert(runtime::detail::hasSyncMsgID<SyncTestPayload>::value);
}

TEST(OutboundMessageTest, PrepareMessageEncodesBodyAndPreservesMessageType)
{
    TestPayload payload;
    payload.m_code = 17U;
    payload.m_value = 0x12345678U;

    std::unique_ptr<runtime::Message, MessageDeleter> message(runtime::prepareMessage(payload));
    ASSERT_NE(message, nullptr);

    std::size_t expectedSize = 0;
    payload.getSerializedSize(expectedSize);
    EXPECT_EQ(message->getMsgType(), TestPayload::MSG_TYPE);
    EXPECT_EQ(message->getMsgBodyLen(), expectedSize);
    EXPECT_EQ(message->getSyncMsgID(), 0U);

    TestPayload decoded;
    ASSERT_EQ(runtime::decodeStrictMessage(decoded, message.get()), 0);
    EXPECT_EQ(decoded.m_code, payload.m_code);
    EXPECT_EQ(decoded.m_value, payload.m_value);
}

TEST(OutboundMessageTest, PrepareMessageCopiesSyncIdWhenPayloadProvidesIt)
{
    SyncTestPayload payload;
    payload.m_code = 9U;
    payload.m_value = 77U;
    payload.m_sysID = 0xABCDEF01U;

    std::unique_ptr<runtime::Message, MessageDeleter> message(runtime::prepareMessage(payload));
    ASSERT_NE(message, nullptr);

    EXPECT_EQ(message->getMsgType(), SyncTestPayload::MSG_TYPE);
    EXPECT_EQ(message->getSyncMsgID(), payload.m_sysID);

    SyncTestPayload decoded;
    ASSERT_EQ(runtime::decodeStrictMessage(decoded, message.get()), 0);
    EXPECT_EQ(decoded.m_code, payload.m_code);
    EXPECT_EQ(decoded.m_value, payload.m_value);
    EXPECT_EQ(decoded.m_sysID, payload.m_sysID);
}
