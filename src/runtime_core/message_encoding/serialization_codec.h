// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/allocator.h"
#include "runtime_core/project_macros.h"
#include "runtime_core/container/runtime_string.h"
#include "runtime_core/container/runtime_string_view.h"
#include "runtime_core/message_encoding/decode_context.h"
#include "runtime_core/message.h"

#include <list>

namespace runtime
{
    class ItemEncoder
    {
    public:
        template <typename T>
        static inline constexpr void getSize(std::size_t& size, T item) noexcept;
    };

    class NetItemEncoder
    {
    public:
        template <typename T>
        static inline void EncodeItem(char*& buf, const T& item) noexcept;
    };

    class HostItemEncoder
    {
    public:
        template <typename T>
        static inline void EncodeItem(char*& buf, const T& item) noexcept;
    };

    class NetItemDecoder
    {
    public:
        template <typename T>
        RUNTIME_CORE_FORCE_INLINE static inline std::int32_t DecodeItemWithReturn(T& item, DecodeContext& cxt) noexcept;

        template <typename T>
        static inline void DecodeItemNoReturn(T& item, char*& code) noexcept;
    };

    class HostItemDecoder
    {
    public:
        template <typename T>
        RUNTIME_CORE_FORCE_INLINE static inline std::int32_t DecodeItemWithReturn(T& item, DecodeContext& cxt) noexcept;

        template <typename T>
        static inline void DecodeItemNoReturn(T& item, char*& code) noexcept;
    };

    inline constexpr void getSerializedSize(std::size_t& size, float attr) noexcept;
    inline constexpr void getSerializedSize(std::size_t& size, double attr) noexcept;
    inline void getSerializedSize(std::size_t& size, std::uint64_t attr) noexcept;
    inline void getSerializedSize(std::size_t& size, std::int64_t attr) noexcept;
    inline void getSerializedSize(std::size_t& size, std::uint32_t attr) noexcept;
    inline void getSerializedSize(std::size_t& size, std::int32_t attr) noexcept;
    inline void getSerializedSize(std::size_t& size, std::uint16_t attr) noexcept;
    inline void getSerializedSize(std::size_t& size, std::int16_t attr) noexcept;
    inline constexpr void getSerializedSize(std::size_t& size, std::uint8_t attr) noexcept;
    inline constexpr void getSerializedSize(std::size_t& size, std::int8_t attr) noexcept;
    inline constexpr void getSerializedSize(std::size_t& size, char attr) noexcept;
    inline constexpr void getSerializedSize(std::size_t& size, bool attr) noexcept;
    inline void getSerializedSize(std::size_t& size, const char* buf) noexcept;

    template <typename T>
    inline void getSerializedSize(std::size_t& size, T* p) noexcept;

    template <typename T>
    inline void getSerializedSize(std::size_t& size, T& t) noexcept;

    inline void getSerializedSize(std::size_t& size, RuntimeString& str) noexcept;
    inline void getSerializedSize(std::size_t& size, RuntimeStringView& str) noexcept;
    template <typename T>
    inline void getSerializedSize(std::size_t& size, std::list<T>& rList) noexcept;

    template <typename T, template <typename...> typename LIST>
    void getListSize(std::size_t& size, LIST<T>& rList) noexcept;

    template <typename T>
    inline void getIntegerSize(std::size_t& size, T i) noexcept;

    //-------------------------------------------------------------------------

    template <typename ENCODER_TYPE>
    inline void encodeValue(char*& buf, float attr) noexcept;

    template <typename ENCODER_TYPE>
    inline void encodeValue(char*& buf, double attr) noexcept;

    template <typename ENCODER_TYPE>
    inline void encodeValue(char*& buf, std::uint64_t attr) noexcept;

    template <typename ENCODER_TYPE>
    inline void encodeValue(char*& buf, std::int64_t attr) noexcept;

    template <typename ENCODER_TYPE>
    inline void encodeValue(char*& buf, std::uint32_t attr) noexcept;

    template <typename ENCODER_TYPE>
    inline void encodeValue(char*& buf, std::int32_t attr) noexcept;

    template <typename ENCODER_TYPE>
    inline void encodeValue(char*& buf, std::uint16_t attr) noexcept;

    template <typename ENCODER_TYPE>
    inline void encodeValue(char*& buf, std::int16_t attr) noexcept;

    template <typename ENCODER_TYPE>
    inline void encodeValue(char*& buf, std::uint8_t attr) noexcept;

    template <typename ENCODER_TYPE>
    inline void encodeValue(char*& buf, std::int8_t attr) noexcept;

    template <typename ENCODER_TYPE>
    inline void encodeValue(char*& buf, char attr) noexcept;

    template <typename ENCODER_TYPE>
    inline void encodeValue(char*& buf, bool attr) noexcept;

    template <typename ENCODER_TYPE>
    inline void encodeValue(char*& buf, const char* data) noexcept;

    template <typename ENCODER_TYPE, typename T>
    inline void encodeValue(char*& buf, T* p) noexcept;

    template <typename ENCODER_TYPE, typename T>
    inline void encodeValue(char*& buf, T& t) noexcept;

    template <typename ENCODER_TYPE>
    inline void encodeValue(char*& buf, RuntimeString& str) noexcept;
    template <typename ENCODER_TYPE>
    inline void encodeValue(char*& buf, RuntimeStringView& str) noexcept;
    template <typename ENCODER_TYPE, typename T>
    inline void encodeValue(char*& buf, std::list<T>& rList) noexcept;

    inline void EncodeBuffer(char*& buf, const char* srcBuf, std::size_t size) noexcept;

    template <typename T>
    inline void EncodeOneByte(char*& buf, T b) noexcept;

    template <typename ENCODER_TYPE, typename STRING_TYPE>
    inline void EncodeString(char*& buf, const STRING_TYPE& str) noexcept;

    template <typename ENCODER_TYPE, typename T, template <typename...> typename LIST>
    void EncodeList(char*& buf, LIST<T>& rList) noexcept;

    template <typename ENCODER_TYPE, typename T>
    inline void EncodeInteger(char*& buf, T t) noexcept;

    //-------------------------------------------------------------------------

    template <typename DECODER_TYPE>
    [[nodiscard]] inline std::int32_t decodeValue(float& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] inline std::int32_t decodeValue(double& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] inline std::int32_t decodeValue(std::uint64_t& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] inline std::int32_t decodeValue(std::int64_t& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] inline std::int32_t decodeValue(std::uint32_t& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] inline std::int32_t decodeValue(std::int32_t& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] inline std::int32_t decodeValue(std::uint16_t& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] inline std::int32_t decodeValue(std::int16_t& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] inline std::int32_t decodeValue(std::uint8_t& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] inline std::int32_t decodeValue(std::int8_t& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] inline std::int32_t decodeValue(char& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] inline std::int32_t decodeValue(bool& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] std::int32_t decodeValue(char* buf, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE, typename T>
    [[nodiscard]] std::int32_t decodeValue(T*& p, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE, typename T>
    [[nodiscard]] inline std::int32_t decodeValue(T& t, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] inline std::int32_t decodeValue(RuntimeString& str, DecodeContext& cxt) noexcept;
    template <typename DECODER_TYPE>
    [[nodiscard]] inline std::int32_t decodeValue(RuntimeStringView& str, DecodeContext& cxt) noexcept;
    template <typename DECODER_TYPE, typename T>
    [[nodiscard]] inline std::int32_t decodeValue(std::list<T>& rList, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE, typename BYTE>
    [[nodiscard]] std::int32_t DecodeBuffer(BYTE* buf, std::uint32_t size, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE, typename T>
    [[nodiscard]] std::int32_t DecodeOneByte(T& byte, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE, typename T>
    [[nodiscard]] RUNTIME_CORE_FORCE_INLINE inline std::int32_t DecodeInteger(T& t, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE, typename BYTE>
    [[nodiscard]] std::int32_t DecodeBuffer(BYTE* buf, std::uint32_t currMaxLen, std::uint32_t nodeMaxLen, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE, typename STRING_TYPE>
    [[nodiscard]] std::int32_t DecodeString(STRING_TYPE& str, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE, typename T, template <typename...> typename LIST>
    [[nodiscard]] std::int32_t DecodeList(LIST<T>& rList, DecodeContext& cxt) noexcept;

    //-------------------------------------------------------------------------

    template <typename DECODER_TYPE>
    [[nodiscard]] std::int32_t destroyValue(float& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] std::int32_t destroyValue(double& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] std::int32_t destroyValue(std::uint64_t& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] std::int32_t destroyValue(std::int64_t& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] std::int32_t destroyValue(std::uint32_t& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] std::int32_t destroyValue(std::int32_t& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] std::int32_t destroyValue(std::uint16_t& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] std::int32_t destroyValue(std::int16_t& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] std::int32_t destroyValue(std::uint8_t& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] std::int32_t destroyValue(std::int8_t& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] std::int32_t destroyValue(char& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] std::int32_t destroyValue(bool& attr, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] std::int32_t destroyValue(char* buf, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE, typename T>
    [[nodiscard]] std::int32_t destroyValue(T*& p, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE, typename T>
    [[nodiscard]] std::int32_t destroyValue(T& t, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE>
    [[nodiscard]] std::int32_t destroyValue(RuntimeString& str, DecodeContext& cxt) noexcept;
    template <typename DECODER_TYPE>
    [[nodiscard]] std::int32_t destroyValue(RuntimeStringView& str, DecodeContext& cxt) noexcept;
    template <typename DECODER_TYPE, typename T>
    [[nodiscard]] std::int32_t destroyValue(std::list<T>& rList, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE, typename BYTE>
    [[nodiscard]] std::int32_t DestroyBuffer(BYTE* buf, std::uint32_t size, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE, typename STRING_TYPE>
    [[nodiscard]] std::int32_t DestroyString(STRING_TYPE& str, DecodeContext& cxt) noexcept;

    template <typename DECODER_TYPE, typename T, template <typename...> typename LIST>
    [[nodiscard]] std::int32_t DestroyList(LIST<T>& rList, DecodeContext& cxt) noexcept;

    //-------------------------------------------------------------------------

    template <typename T, typename ENCODER>
    [[nodiscard]] std::int32_t encodeMessageImpl(T& t, char*& msgBuf, std::size_t& msgBufLen) noexcept;

    template <typename T>
    [[nodiscard]] std::int32_t encodeMessage(T& t, char*& msgBuf, std::size_t& msgBufLen) noexcept;

    template <typename T>
    [[nodiscard]] std::int32_t encodeHostMessage(T& t, char*& msgBuf, std::size_t& msgBufLen) noexcept;

    template <typename T, typename ENCODER>
    std::size_t encodeMessageImpl(T& t, char* msgBuf) noexcept;

    template <typename T>
    std::size_t encodeMessage(T& t, char* msgBuf) noexcept;

    template <typename T>
    std::size_t encodeHostMessage(T& t, char* msgBuf) noexcept;

    template <typename T>
    [[nodiscard]] std::int32_t decodeMessage(T& t, const char* msg, const std::size_t msgBufLen) noexcept;

    template <typename T>
    [[nodiscard]] std::int32_t decodeHostMessage(T& t, const char* msg, const std::size_t msgBufLen) noexcept;

    template <typename T>
    [[nodiscard]] std::int32_t decodeStrictMessage(T& t, const char* msg, const std::size_t msgBufLen) noexcept;

    template <typename T>
    [[nodiscard]] std::int32_t decodeStrictHostMessage(T& t, const char* msg, const std::size_t msgBufLen) noexcept;

    template <typename T>
    std::size_t getEncodedSize(T& t) noexcept;

    template <typename T>
    void encodeToString(RuntimeString& str, T& t) noexcept;

    template <typename T>
    std::int32_t encodeMessage(Message*& message, T& t) noexcept;

    template <typename T, typename ALLOCATOR_TYPE>
    std::int32_t encodeMessage(Message*& message, T& t, ALLOCATOR_TYPE& rAllocator) noexcept;

    template <typename T>
    inline std::int32_t decodeMessage(T& t, Message* message) noexcept;

    template <typename T>
    inline std::int32_t decodeHostMessage(T& t, Message* message) noexcept;

    template <typename T>
    inline std::int32_t decodeStrictMessage(T& t, Message* message) noexcept;

    template <typename T>
    inline std::int32_t decodeStrictHostMessage(T& t, Message* message) noexcept;

    template <typename T>
    void destroyEncodedValue(T& t, Message* message) noexcept;
} // namespace runtime

#define DEF_HOST_ENCODE(buf, bufLen, obj)              \
    std::size_t buf##encoderSize = 0;                   \
    obj.getSerializedSize(buf##encoderSize);                   \
    bufLen = buf##encoderSize;                         \
    buf = static_cast<char*>(alloca(bufLen));          \
    obj.template encodeValue<runtime::HostItemEncoder>(buf); \
    buf -= buf##encoderSize;

#define DEF_ENCODE(buf, bufLen, obj)                  \
    std::size_t buf##encoderSize = 0;                  \
    obj.getSerializedSize(buf##encoderSize);                  \
    bufLen = buf##encoderSize;                        \
    buf = static_cast<char*>(alloca(bufLen));         \
    obj.template encodeValue<runtime::NetItemEncoder>(buf); \
    buf -= buf##encoderSize;

#include "runtime_core/message_encoding/serialization_codec.inl"
