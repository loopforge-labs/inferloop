// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <array>
#include <cstdint>
#include <cstring>
#include <list>
#include <memory>
#include <string>

#include <gtest/gtest.h>

#include "runtime_core/allocator.h"
#include "runtime_core/container/runtime_string.h"
#include "runtime_core/container/runtime_string_view.h"
#include "runtime_core/message.h"
#include "runtime_core/message_encoding/serialization_codec.h"
#include "runtime_core/outbound_message.h"

namespace
{
    struct CodecPayload
    {
        std::uint16_t code = 0;
        bool enabled = false;
        runtime::RuntimeString text;
        std::list<std::uint16_t> values;

        void getSerializedSize(std::size_t& size) noexcept
        {
            runtime::getSerializedSize(size, code);
            runtime::getSerializedSize(size, enabled);
            runtime::getSerializedSize(size, text);
            runtime::getSerializedSize(size, values);
        }

        template <typename ENCODER_TYPE>
        void encodeValue(char*& buf) noexcept
        {
            runtime::encodeValue<ENCODER_TYPE>(buf, code);
            runtime::encodeValue<ENCODER_TYPE>(buf, enabled);
            runtime::encodeValue<ENCODER_TYPE>(buf, text);
            runtime::encodeValue<ENCODER_TYPE>(buf, values);
        }

        template <typename DECODER_TYPE>
        std::int32_t decodeValue(runtime::DecodeContext& cxt) noexcept
        {
            if (runtime::decodeValue<DECODER_TYPE>(code, cxt) != 0) { return -1; }
            if (runtime::decodeValue<DECODER_TYPE>(enabled, cxt) != 0) { return -1; }
            if (runtime::decodeValue<DECODER_TYPE>(text, cxt) != 0) { return -1; }
            return runtime::decodeValue<DECODER_TYPE>(values, cxt);
        }

        template <typename DECODER_TYPE>
        std::int32_t destroyValue(runtime::DecodeContext& cxt) noexcept
        {
            if (runtime::destroyValue<DECODER_TYPE>(code, cxt) != 0) { return -1; }
            if (runtime::destroyValue<DECODER_TYPE>(enabled, cxt) != 0) { return -1; }
            if (runtime::destroyValue<DECODER_TYPE>(text, cxt) != 0) { return -1; }
            return runtime::destroyValue<DECODER_TYPE>(values, cxt);
        }
    };

    struct MessageCodecPayload
    {
        static constexpr std::uint16_t MSG_TYPE = 0x5511U;

        CodecPayload payload;

        void getSerializedSize(std::size_t& size) noexcept
        {
            payload.getSerializedSize(size);
        }

        template <typename ENCODER_TYPE>
        void encodeValue(char*& buf) noexcept
        {
            payload.template encodeValue<ENCODER_TYPE>(buf);
        }

        template <typename DECODER_TYPE>
        std::int32_t decodeValue(runtime::DecodeContext& cxt) noexcept
        {
            return payload.template decodeValue<DECODER_TYPE>(cxt);
        }

        template <typename DECODER_TYPE>
        std::int32_t destroyValue(runtime::DecodeContext& cxt) noexcept
        {
            return payload.template destroyValue<DECODER_TYPE>(cxt);
        }
    };

    struct MessageDeleter
    {
        void operator()(runtime::Message* message) const noexcept
        {
            runtime::deleteMessage(message);
        }
    };

    struct StringViewPayload
    {
        runtime::RuntimeStringView view;

        void getSerializedSize(std::size_t& size) noexcept
        {
            runtime::getSerializedSize(size, view);
        }

        template <typename ENCODER_TYPE>
        void encodeValue(char*& buf) noexcept
        {
            runtime::encodeValue<ENCODER_TYPE>(buf, view);
        }

        template <typename DECODER_TYPE>
        std::int32_t decodeValue(runtime::DecodeContext& cxt) noexcept
        {
            return runtime::decodeValue<DECODER_TYPE>(view, cxt);
        }

        template <typename DECODER_TYPE>
        std::int32_t destroyValue(runtime::DecodeContext& cxt) noexcept
        {
            return runtime::destroyValue<DECODER_TYPE>(view, cxt);
        }
    };

    struct ScalarPayload
    {
        std::uint32_t number = 0;
        runtime::RuntimeString text;

        void getSerializedSize(std::size_t& size) noexcept
        {
            runtime::getSerializedSize(size, number);
            runtime::getSerializedSize(size, text);
        }

        template <typename ENCODER_TYPE>
        void encodeValue(char*& buf) noexcept
        {
            runtime::encodeValue<ENCODER_TYPE>(buf, number);
            runtime::encodeValue<ENCODER_TYPE>(buf, text);
        }

        template <typename DECODER_TYPE>
        std::int32_t decodeValue(runtime::DecodeContext& cxt) noexcept
        {
            if (runtime::decodeValue<DECODER_TYPE>(number, cxt) != 0) { return -1; }
            return runtime::decodeValue<DECODER_TYPE>(text, cxt);
        }

        template <typename DECODER_TYPE>
        std::int32_t destroyValue(runtime::DecodeContext& cxt) noexcept
        {
            if (runtime::destroyValue<DECODER_TYPE>(number, cxt) != 0) { return -1; }
            return runtime::destroyValue<DECODER_TYPE>(text, cxt);
        }
    };
}

TEST(SerializationCodecTest, HeapBufferEncodeAndStrictDecodeRoundTripPayload)
{
    CodecPayload payload;
    payload.code = 37U;
    payload.enabled = true;
    payload.text = "inferloop";
    payload.values = {1U, 3U, 5U, 7U};

    char* buffer = nullptr;
    std::size_t bufferLen = 0;
    ASSERT_EQ(runtime::encodeMessage(payload, buffer, bufferLen), 0);
    ASSERT_NE(buffer, nullptr);

    CodecPayload decoded;
    ASSERT_EQ(runtime::decodeStrictMessage(decoded, buffer, bufferLen), 0);
    EXPECT_EQ(decoded.code, payload.code);
    EXPECT_EQ(decoded.enabled, payload.enabled);
    EXPECT_STREQ(decoded.text.c_str(), payload.text.c_str());
    EXPECT_EQ(decoded.values, payload.values);

    RUNTIME_CORE_SIZE_FREE(buffer, bufferLen);
}

TEST(SerializationCodecTest, StrictDecodeRejectsTrailingBytesButNonStrictDecodeAllowsThem)
{
    CodecPayload payload;
    payload.code = 9U;
    payload.enabled = false;
    payload.text = "codec";
    payload.values = {10U, 20U};

    char* buffer = nullptr;
    std::size_t bufferLen = 0;
    ASSERT_EQ(runtime::encodeMessage(payload, buffer, bufferLen), 0);
    ASSERT_NE(buffer, nullptr);

    char* enlarged = static_cast<char*>(RUNTIME_CORE_SIZE_REALLOC(buffer, bufferLen, bufferLen + 1U));
    ASSERT_NE(enlarged, nullptr);
    enlarged[bufferLen] = '\0';
    buffer = enlarged;

    CodecPayload nonStrictDecoded;
    EXPECT_EQ(runtime::decodeMessage(nonStrictDecoded, buffer, bufferLen + 1U), 0);

    CodecPayload strictDecoded;
    EXPECT_EQ(runtime::decodeStrictMessage(strictDecoded, buffer, bufferLen + 1U), -1);

    RUNTIME_CORE_SIZE_FREE(buffer, bufferLen + 1U);
}

TEST(SerializationCodecTest, TruncatedBufferFailsDecoding)
{
    CodecPayload payload;
    payload.code = 100U;
    payload.enabled = true;
    payload.text = "truncated";
    payload.values = {2U, 4U, 6U};

    char* buffer = nullptr;
    std::size_t bufferLen = 0;
    ASSERT_EQ(runtime::encodeMessage(payload, buffer, bufferLen), 0);
    ASSERT_GT(bufferLen, 1U);

    CodecPayload decoded;
    EXPECT_EQ(runtime::decodeMessage(decoded, buffer, bufferLen - 1U), -1);

    RUNTIME_CORE_SIZE_FREE(buffer, bufferLen);
}

TEST(SerializationCodecTest, MessageWrapperRoundTripsAndDestroyEncodedValueConsumesBody)
{
    MessageCodecPayload payload;
    payload.payload.code = 88U;
    payload.payload.enabled = true;
    payload.payload.text = "message-body";
    payload.payload.values = {8U, 16U};

    std::unique_ptr<runtime::Message, MessageDeleter> message(runtime::newMessage(0U, MessageCodecPayload::MSG_TYPE));
    message.reset(runtime::prepareMessage(payload));
    ASSERT_NE(message, nullptr);
    EXPECT_EQ(message->getMsgType(), MessageCodecPayload::MSG_TYPE);

    MessageCodecPayload decoded;
    ASSERT_EQ(runtime::decodeStrictMessage(decoded, message.get()), 0);
    EXPECT_EQ(decoded.payload.code, payload.payload.code);
    EXPECT_EQ(decoded.payload.enabled, payload.payload.enabled);
    EXPECT_STREQ(decoded.payload.text.c_str(), payload.payload.text.c_str());
    EXPECT_EQ(decoded.payload.values, payload.payload.values);

    MessageCodecPayload destroyProbe;
    runtime::destroyEncodedValue(destroyProbe, message.get());
    SUCCEED();
}

TEST(SerializationCodecTest, RuntimeStringViewDecodesAsNonOwningViewIntoBuffer)
{
    StringViewPayload source;
    source.view.Assign("view-payload", 12U);
    char* buffer = nullptr;
    std::size_t bufferLen = 0;
    ASSERT_EQ(runtime::encodeMessage(source, buffer, bufferLen), 0);

    StringViewPayload decoded;
    ASSERT_EQ(runtime::decodeStrictMessage(decoded, buffer, bufferLen), 0);
    EXPECT_EQ(decoded.view.Size(), source.view.Size());
    EXPECT_EQ(std::string(decoded.view.data(), decoded.view.Size()),
              std::string(source.view.data(), source.view.Size()));

    RUNTIME_CORE_SIZE_FREE(buffer, bufferLen);
}

TEST(SerializationCodecTest, EncodedSizeAndEncodeToStringMatchObjectSerialization)
{
    ScalarPayload payload;
    payload.number = 42U;
    payload.text = "hello";

    const std::size_t size = runtime::getEncodedSize(payload);
    EXPECT_GT(size, 0U);

    runtime::RuntimeString encoded;
    runtime::encodeToString(encoded, payload);
    EXPECT_EQ(encoded.Size(), size);

    ScalarPayload decoded;
    ASSERT_EQ(runtime::decodeStrictMessage(decoded, encoded.data(), encoded.Size()), 0);
    EXPECT_EQ(decoded.number, payload.number);
    EXPECT_STREQ(decoded.text.c_str(), payload.text.c_str());
}

TEST(SerializationCodecTest, ZeroLengthDecodeAndDestroyBuffersSucceedWithoutMovement)
{
    const std::array<char, 3> raw = {'a', 'b', 'c'};

    runtime::DecodeContext decodeContext(raw.data(), raw.size());
    char one = 'x';
    ASSERT_EQ((runtime::DecodeBuffer<runtime::HostItemDecoder>(&one, 0U, decodeContext)), 0);
    EXPECT_EQ(decodeContext.getCurOffset(), 0U);
    EXPECT_EQ(one, 'x');

    runtime::DecodeContext destroyContext(raw.data(), raw.size());
    ASSERT_EQ((runtime::DestroyBuffer<runtime::HostItemDecoder>(&one, 0U, destroyContext)), 0);
    EXPECT_EQ(destroyContext.getCurOffset(), 0U);
}

TEST(SerializationCodecTest, DecodeBufferWithNodeLengthConsumesWholeNodeWhileCopyingSubset)
{
    const std::array<char, 5> raw = {'a', 'b', 'c', 'd', 'e'};
    runtime::DecodeContext cxt(raw.data(), raw.size());

    char out[3] = {};
    ASSERT_EQ((runtime::DecodeBuffer<runtime::HostItemDecoder>(out, 3U, 5U, cxt)), 0);
    EXPECT_EQ(std::string(out, 3), "abc");
    EXPECT_EQ(cxt.getCurOffset(), 5U);
    EXPECT_EQ(cxt.getCurBufLen(), 0U);
}

TEST(SerializationCodecTest, CharPointerDecodeRequiresNullTerminator)
{
    char terminated[] = {'o', 'k', '\0', 'x'};
    runtime::DecodeContext okContext(terminated, 4U);
    char out[8] = {};
    ASSERT_EQ(runtime::decodeValue<runtime::HostItemDecoder>(out, okContext), 0);
    EXPECT_STREQ(out, "ok");
    EXPECT_EQ(okContext.getCurOffset(), 3U);

    char unterminated[] = {'n', 'o'};
    runtime::DecodeContext badContext(unterminated, 2U);
    EXPECT_EQ(runtime::decodeValue<runtime::HostItemDecoder>(out, badContext), -1);
}

TEST(SerializationCodecTest, DecodeAndDestroyStringHandleEmptyPayloads)
{
    std::uint32_t zero = 0U;
    char buffer[sizeof(zero)] = {};
    char* writer = buffer;
    runtime::encodeValue<runtime::HostItemEncoder>(writer, zero);

    runtime::RuntimeString decoded("seed");
    runtime::DecodeContext decodeContext(buffer, sizeof(buffer));
    ASSERT_EQ((runtime::DecodeString<runtime::HostItemDecoder>(decoded, decodeContext)), 0);
    EXPECT_TRUE(decoded.isEmpty());
    EXPECT_EQ(decodeContext.getCurBufLen(), 0U);

    runtime::RuntimeString destroyProbe("seed");
    runtime::DecodeContext destroyContext(buffer, sizeof(buffer));
    ASSERT_EQ((runtime::DestroyString<runtime::HostItemDecoder>(destroyProbe, destroyContext)), 0);
    EXPECT_EQ(destroyContext.getCurBufLen(), 0U);
}

TEST(SerializationCodecTest, DecodeAndDestroyListHandleEmptyCollections)
{
    std::uint32_t zero = 0U;
    char buffer[sizeof(zero)] = {};
    char* writer = buffer;
    runtime::encodeValue<runtime::HostItemEncoder>(writer, zero);

    std::list<std::uint16_t> values = {1U, 2U};
    runtime::DecodeContext decodeContext(buffer, sizeof(buffer));
    ASSERT_EQ((runtime::DecodeList<runtime::HostItemDecoder, std::uint16_t, std::list>(values, decodeContext)), 0);
    EXPECT_TRUE(values.empty());

    values = {3U, 4U};
    runtime::DecodeContext destroyContext(buffer, sizeof(buffer));
    ASSERT_EQ((runtime::DestroyList<runtime::HostItemDecoder, std::uint16_t, std::list>(values, destroyContext)), 0);
    EXPECT_EQ(values.size(), 2U);
    EXPECT_EQ(destroyContext.getCurBufLen(), 0U);
}
