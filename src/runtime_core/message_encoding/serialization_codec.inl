// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/project_assert.h"

#include "runtime_core/os/os_last_error.h"
#include "runtime_core/container/runtime_string.h"
#include "runtime_core/utils/byte_order.h"

template <typename T>
inline constexpr void runtime::ItemEncoder::getSize(std::size_t& size, [[maybe_unused]] T item) noexcept
{
    size += sizeof(T);
}

template <typename T>
inline void runtime::NetItemEncoder::EncodeItem(char*& buf, const T& item) noexcept
{
    static_assert(std::is_trivially_copyable_v<T>, "NetItemEncoder requires trivially copyable type");

    T temp = item;
    RUNTIME_CORE_HTONX(temp);
    std::memcpy(buf, &temp, sizeof(T));
    buf += sizeof(T);
}

template <typename T>
inline void runtime::HostItemEncoder::EncodeItem(char*& buf, const T& item) noexcept
{
    static_assert(std::is_trivially_copyable_v<T>, "HostItemEncoder requires trivially copyable type");

    std::memcpy(buf, &item, sizeof(T));
    buf += sizeof(T);
}

template <typename T>
RUNTIME_CORE_FORCE_INLINE inline std::int32_t runtime::NetItemDecoder::DecodeItemWithReturn(T& item, DecodeContext& cxt) noexcept
{
    static_assert(std::is_trivially_copyable_v<T>, "NetItemDecoder requires trivially copyable type");

    if (RUNTIME_CORE_LIKELY(cxt.getCurBufLen() >= sizeof(T)))
    {
        std::memcpy(&item, cxt.getCurBuf(), sizeof(T));
        RUNTIME_CORE_NTOHX(item);
        cxt.AddOffset(sizeof(T));
        return 0;
    }

    return -1;
}

template <typename T>
inline void runtime::NetItemDecoder::DecodeItemNoReturn(T& item, char*& code) noexcept
{
    static_assert(std::is_trivially_copyable_v<T>, "NetItemDecoder requires trivially copyable type");

    std::memcpy(&item, code, sizeof(T));
    RUNTIME_CORE_NTOHX(item);
    code += sizeof(T);
}

template <typename T>
RUNTIME_CORE_FORCE_INLINE inline std::int32_t runtime::HostItemDecoder::DecodeItemWithReturn(T& item, DecodeContext& cxt) noexcept
{
    static_assert(std::is_trivially_copyable_v<T>, "HostItemDecoder requires trivially copyable type");

    if (RUNTIME_CORE_LIKELY(cxt.getCurBufLen() >= sizeof(T)))
    {
        std::memcpy(&item, cxt.getCurBuf(), sizeof(T));
        cxt.AddOffset(sizeof(T));
        return 0;
    }

    return -1;
}

template <typename T>
inline void runtime::HostItemDecoder::DecodeItemNoReturn(T& item, char*& code) noexcept
{
    static_assert(std::is_trivially_copyable_v<T>, "HostItemDecoder requires trivially copyable type");

    std::memcpy(&item, code, sizeof(T));
    code += sizeof(T);
}

inline constexpr void runtime::getSerializedSize(std::size_t& size, const float attr) noexcept
{
    RUNTIME_CORE_ASSERT(size <= static_cast<std::size_t>(-1) - sizeof(attr));
    size += sizeof(attr);
}

inline constexpr void runtime::getSerializedSize(std::size_t& size, const double attr) noexcept
{
    RUNTIME_CORE_ASSERT(size <= static_cast<std::size_t>(-1) - sizeof(attr));
    size += sizeof(attr);
}

inline void runtime::getSerializedSize(std::size_t& size, const std::uint64_t attr) noexcept
{
    getIntegerSize(size, attr);
}

inline void runtime::getSerializedSize(std::size_t& size, const std::int64_t attr) noexcept
{
    getIntegerSize(size, attr);
}

inline void runtime::getSerializedSize(std::size_t& size, const std::uint32_t attr) noexcept
{
    getIntegerSize(size, attr);
}

inline void runtime::getSerializedSize(std::size_t& size, const std::int32_t attr) noexcept
{
    getIntegerSize(size, attr);
}

inline void runtime::getSerializedSize(std::size_t& size, const std::uint16_t attr) noexcept
{
    getIntegerSize(size, attr);
}

inline void runtime::getSerializedSize(std::size_t& size, const std::int16_t attr) noexcept
{
    getIntegerSize(size, attr);
}

inline constexpr void runtime::getSerializedSize(std::size_t& size, const std::uint8_t attr) noexcept
{
    size += sizeof(attr);
}

inline constexpr void runtime::getSerializedSize(std::size_t& size, const std::int8_t attr) noexcept
{
    size += sizeof(attr);
}

inline constexpr void runtime::getSerializedSize(std::size_t& size, const char attr) noexcept
{
    size += sizeof(attr);
}

inline constexpr void runtime::getSerializedSize(std::size_t& size, const bool attr) noexcept
{
    size += sizeof(attr);
}

inline void runtime::getSerializedSize(std::size_t& size, const char* buf) noexcept
{
    const std::size_t add = std::strlen(buf);
    RUNTIME_CORE_ASSERT(size <= static_cast<std::size_t>(-1) - add);
    size += add;
}

template <typename T>
inline void runtime::getSerializedSize(std::size_t& size, T* p) noexcept
{
    size += sizeof(p);
}

template <typename T>
inline void runtime::getSerializedSize(std::size_t& size, T& t) noexcept
{
    t.getSerializedSize(size);
}

inline void runtime::getSerializedSize(std::size_t& size, RuntimeString& str) noexcept
{
    getIntegerSize(size, static_cast<std::uint32_t>(str.Size()));
    size += str.Size();
}

inline void runtime::getSerializedSize(std::size_t& size, RuntimeStringView& str) noexcept
{
    getIntegerSize(size, static_cast<std::uint32_t>(str.Size()));
    size += static_cast<std::uint32_t>(str.Size());
}

template <typename T>
inline void runtime::getSerializedSize(std::size_t& size, std::list<T>& rList) noexcept
{
    runtime::getListSize<T, std::list>(size, rList);
}

template <typename T, template <typename...> typename LIST>
void runtime::getListSize(std::size_t& size, LIST<T>& rList) noexcept
{
    getIntegerSize(size, static_cast<std::uint32_t>(rList.size()));

    for (auto& it : rList)
    {
        getSerializedSize(size, it);
    }
}

template <typename T>
inline void runtime::getIntegerSize(std::size_t& size, const T i) noexcept
{
    static_assert(std::is_integral_v<T>, "T must be an integral type");

    size += sizeof(i);
}

//-------------------------------------------------------------------------
template <typename ENCODER_TYPE>
inline void runtime::encodeValue(char*& buf, const float attr) noexcept
{
    ENCODER_TYPE::EncodeItem(buf, attr);
}

template <typename ENCODER_TYPE>
inline void runtime::encodeValue(char*& buf, const double attr) noexcept
{
    ENCODER_TYPE::EncodeItem(buf, attr);
}

template <typename ENCODER_TYPE>
inline void runtime::encodeValue(char*& buf, const std::uint64_t attr) noexcept
{
    runtime::EncodeInteger<ENCODER_TYPE>(buf, attr);
}

template <typename ENCODER_TYPE>
inline void runtime::encodeValue(char*& buf, const std::int64_t attr) noexcept
{
    runtime::EncodeInteger<ENCODER_TYPE>(buf, attr);
}

template <typename ENCODER_TYPE>
inline void runtime::encodeValue(char*& buf, const std::uint32_t attr) noexcept
{
    runtime::EncodeInteger<ENCODER_TYPE>(buf, attr);
}

template <typename ENCODER_TYPE>
inline void runtime::encodeValue(char*& buf, const std::int32_t attr) noexcept
{
    runtime::EncodeInteger<ENCODER_TYPE>(buf, attr);
}

template <typename ENCODER_TYPE>
inline void runtime::encodeValue(char*& buf, const std::uint16_t attr) noexcept
{
    runtime::EncodeInteger<ENCODER_TYPE>(buf, attr);
}

template <typename ENCODER_TYPE>
inline void runtime::encodeValue(char*& buf, const std::int16_t attr) noexcept
{
    runtime::EncodeInteger<ENCODER_TYPE>(buf, attr);
}

template <typename ENCODER_TYPE>
inline void runtime::encodeValue(char*& buf, const std::uint8_t attr) noexcept
{
    EncodeOneByte(buf, attr);
}

template <typename ENCODER_TYPE>
inline void runtime::encodeValue(char*& buf, const std::int8_t attr) noexcept
{
    EncodeOneByte(buf, attr);
}

template <typename ENCODER_TYPE>
inline void runtime::encodeValue(char*& buf, const char attr) noexcept
{
    EncodeOneByte(buf, attr);
}

template <typename ENCODER_TYPE>
inline void runtime::encodeValue(char*& buf, const bool attr) noexcept
{
    EncodeOneByte(buf, attr);
}

template <typename ENCODER_TYPE>
inline void runtime::encodeValue(char*& buf, const char* data) noexcept
{
    EncodeBuffer(buf, data, strlen(data));
}

template <typename ENCODER_TYPE, typename T>
inline void runtime::encodeValue(char*& buf, T* p) noexcept
{
    std::memcpy(buf, &p, sizeof(T*));
    buf += sizeof(T*);
}

template <typename ENCODER_TYPE, typename STRING_TYPE>
inline void runtime::EncodeString(char*& buf, const STRING_TYPE& str) noexcept
{
    // Generic fallback expects STRING_TYPE with Size()
    const std::uint32_t len32 = static_cast<std::uint32_t>(str.size());

    runtime::EncodeInteger<ENCODER_TYPE>(buf, len32);
    if (RUNTIME_CORE_LIKELY(len32))
    {
        runtime::EncodeBuffer(buf, str.c_str(), static_cast<std::size_t>(len32));
    }
}

template <typename ENCODER_TYPE, typename T>
inline void runtime::encodeValue(char*& buf, T& t) noexcept
{
    t.template encodeValue<ENCODER_TYPE>(buf);
}

template <typename ENCODER_TYPE>
inline void runtime::encodeValue(char*& buf, RuntimeString& str) noexcept
{
    runtime::EncodeString<ENCODER_TYPE>(buf, str);
}

template <typename ENCODER_TYPE>
inline void runtime::encodeValue(char*& buf, RuntimeStringView& str) noexcept
{
    runtime::EncodeString<ENCODER_TYPE>(buf, str);
}

template <typename ENCODER_TYPE, typename T>
inline void runtime::encodeValue(char*& buf, std::list<T>& rList) noexcept
{
    runtime::EncodeList<ENCODER_TYPE, T, std::list>(buf, rList);
}

template <typename ENCODER_TYPE, typename T, template <typename...> typename LIST>
void runtime::EncodeList(char*& buf, LIST<T>& rList) noexcept
{
    // Size has already been validated in getListSize
    const std::uint32_t len32 = static_cast<std::uint32_t>(rList.size());
    runtime::EncodeInteger<ENCODER_TYPE>(buf, len32);

    for (auto& it : rList)
    {
        runtime::encodeValue<ENCODER_TYPE>(buf, it);
    }
}

inline void runtime::EncodeBuffer(char*& buf, const char* srcBuf, const std::size_t size) noexcept
{
    std::memcpy(buf, srcBuf, size);
    buf += size;
}

template <typename T>
inline void runtime::EncodeOneByte(char*& buf, const T b) noexcept
{
    *buf = static_cast<char>(b);
    ++buf;
}

template <typename ENCODER_TYPE, typename T>
inline void runtime::EncodeInteger(char*& buf, const T t) noexcept
{
    static_assert(std::is_integral_v<T>, "T must be an integral type");

    ENCODER_TYPE::EncodeItem(buf, t);
}

//-------------------------------------------------------------------------
template <typename DECODER_TYPE>
inline std::int32_t runtime::decodeValue(float& attr, DecodeContext& cxt) noexcept
{
    return DECODER_TYPE::DecodeItemWithReturn(attr, cxt);
}

template <typename DECODER_TYPE>
inline std::int32_t runtime::decodeValue(double& attr, DecodeContext& cxt) noexcept
{
    return DECODER_TYPE::DecodeItemWithReturn(attr, cxt);
}

template <typename DECODER_TYPE>
inline std::int32_t runtime::decodeValue(std::uint64_t& attr, DecodeContext& cxt) noexcept
{
    return runtime::DecodeInteger<DECODER_TYPE>(attr, cxt);
}

template <typename DECODER_TYPE>
inline std::int32_t runtime::decodeValue(std::int64_t& attr, DecodeContext& cxt) noexcept
{
    return runtime::DecodeInteger<DECODER_TYPE>(attr, cxt);
}

template <typename DECODER_TYPE>
inline std::int32_t runtime::decodeValue(std::uint32_t& attr, DecodeContext& cxt) noexcept
{
    return runtime::DecodeInteger<DECODER_TYPE>(attr, cxt);
}

template <typename DECODER_TYPE>
inline std::int32_t runtime::decodeValue(std::int32_t& attr, DecodeContext& cxt) noexcept
{
    return runtime::DecodeInteger<DECODER_TYPE>(attr, cxt);
}

template <typename DECODER_TYPE>
inline std::int32_t runtime::decodeValue(std::uint16_t& attr, DecodeContext& cxt) noexcept
{
    return runtime::DecodeInteger<DECODER_TYPE>(attr, cxt);
}

template <typename DECODER_TYPE>
inline std::int32_t runtime::decodeValue(std::int16_t& attr, DecodeContext& cxt) noexcept
{
    return runtime::DecodeInteger<DECODER_TYPE>(attr, cxt);
}

template <typename DECODER_TYPE>
inline std::int32_t runtime::decodeValue(std::uint8_t& attr, DecodeContext& cxt) noexcept
{
    return runtime::DecodeOneByte<DECODER_TYPE, std::uint8_t>(attr, cxt);
}

template <typename DECODER_TYPE>
inline std::int32_t runtime::decodeValue(std::int8_t& attr, DecodeContext& cxt) noexcept
{
    return runtime::DecodeOneByte<DECODER_TYPE, std::int8_t>(attr, cxt);
}

template <typename DECODER_TYPE>
inline std::int32_t runtime::decodeValue(char& attr, DecodeContext& cxt) noexcept
{
    return runtime::DecodeOneByte<DECODER_TYPE, char>(attr, cxt);
}

template <typename DECODER_TYPE>
inline std::int32_t runtime::decodeValue(bool& attr, DecodeContext& cxt) noexcept
{
    return runtime::DecodeOneByte<DECODER_TYPE, bool>(attr, cxt);
}

template <typename DECODER_TYPE, typename T>
std::int32_t runtime::decodeValue(T*& p, DecodeContext& cxt) noexcept
{
    if (RUNTIME_CORE_LIKELY(cxt.getCurBufLen() >= static_cast<std::int32_t>(sizeof(T*))))
    {
        std::memcpy(&p, cxt.getCurBuf(), sizeof(T*));

        cxt.AddOffset(sizeof(T*));

        return 0;
    }

    return -1;
}

template <typename DECODER_TYPE, typename T>
inline std::int32_t runtime::decodeValue(T& t, DecodeContext& cxt) noexcept
{
    return t.template decodeValue<DECODER_TYPE>(cxt);
}

template <typename DECODER_TYPE>
inline std::int32_t runtime::decodeValue(RuntimeString& str, DecodeContext& cxt) noexcept
{
    return runtime::DecodeString<DECODER_TYPE>(str, cxt);
}

template <typename DECODER_TYPE>
inline std::int32_t runtime::decodeValue(RuntimeStringView& str, DecodeContext& cxt) noexcept
{
    return runtime::DecodeString<DECODER_TYPE>(str, cxt);
}

template <typename DECODER_TYPE, typename T>
inline std::int32_t runtime::decodeValue(std::list<T>& rList, DecodeContext& cxt) noexcept
{
    return runtime::DecodeList<DECODER_TYPE, T, std::list>(rList, cxt);
}

template <typename DECODER_TYPE, typename STRING_TYPE>
std::int32_t runtime::DecodeString(STRING_TYPE& str, DecodeContext& cxt) noexcept
{
    // Generic fallback expects STRING_TYPE with Assign()/Clear()
    std::uint32_t size;

    if (RUNTIME_CORE_UNLIKELY(runtime::DecodeInteger<DECODER_TYPE>(size, cxt)))
    {
        return -1;
    }

    if (RUNTIME_CORE_LIKELY(size > 0))
    {
        if (RUNTIME_CORE_LIKELY(cxt.getCurBufLen() >= size))
        {
            str.assign(cxt.getCurBuf(), size);
            cxt.AddOffset(size);

            return 0;
        }

        return -1;
    }
    str.clear();

    return 0;
}

template <typename DECODER_TYPE, typename T, template <typename...> typename LIST>
std::int32_t runtime::DecodeList(LIST<T>& rList, DecodeContext& cxt) noexcept
{
    std::uint32_t num;

    if (RUNTIME_CORE_UNLIKELY(runtime::DecodeInteger<DECODER_TYPE>(num, cxt)))
    {
        return -1;
    }

    rList.clear();
    for (std::uint32_t i = 0; i < num; ++i)
    {
        T t;

        if (RUNTIME_CORE_UNLIKELY(runtime::decodeValue<DECODER_TYPE>(t, cxt)))
        {
            return -1;
        }

        rList.push_back(t);
    }

    return 0;
}

template <typename DECODER_TYPE, typename T>
std::int32_t runtime::DecodeOneByte(T& byte, DecodeContext& cxt) noexcept
{
    if (RUNTIME_CORE_LIKELY(cxt.getCurBufLen() >= 1))
    {
        byte = static_cast<T>(*cxt.getCurBuf());
        cxt.AddOffset(1);

        return 0;
    }

    return -1;
}

template <typename DECODER_TYPE, typename BYTE>
std::int32_t runtime::DecodeBuffer(BYTE* buf, const std::uint32_t size, DecodeContext& cxt) noexcept
{
    // Zero-length is valid: nothing to copy and no offset advance
    if (RUNTIME_CORE_UNLIKELY(size == 0))
    {
        return 0;
    }

    if (RUNTIME_CORE_LIKELY(cxt.getCurBufLen() >= static_cast<std::size_t>(size)))
    {
        std::memcpy(buf, cxt.getCurBuf(), size);
        cxt.AddOffset(size);

        return 0;
    }

    return -1;
}

template <typename DECODER_TYPE, typename BYTE>
std::int32_t runtime::DecodeBuffer(BYTE* buf, const std::uint32_t currMaxLen, const std::uint32_t nodeMaxLen, DecodeContext& cxt) noexcept
{
    const std::size_t len = cxt.getCurBufLen();

    if (RUNTIME_CORE_LIKELY(nodeMaxLen <= len))
    {
        if (RUNTIME_CORE_LIKELY(len >= currMaxLen))
        {
            if (currMaxLen)
            {
                std::memcpy(buf, cxt.getCurBuf(), currMaxLen);
            }
            // Always advance by the full node length on success
            cxt.AddOffset(nodeMaxLen);
            return 0;
        }

        return -1;
    }

    return -1;
}

template <typename DECODER_TYPE, typename T>
RUNTIME_CORE_FORCE_INLINE inline std::int32_t runtime::DecodeInteger(T& t, DecodeContext& cxt) noexcept
{
    static_assert(std::is_integral_v<T>, "T must be an integral type");
    return DECODER_TYPE::DecodeItemWithReturn(t, cxt);
}

template <typename DECODER_TYPE>
std::int32_t runtime::decodeValue(char* buf, DecodeContext& cxt) noexcept
{
    const char* start = cxt.getCurBuf();
    const char* end = cxt.End();
    const char* p = start;

    while (p < end)
    {
        if (!(*p))
        {
            break;
        }
        ++p;
    }

    if (RUNTIME_CORE_LIKELY(p < end))
    {
        const auto size = static_cast<std::uint32_t>(p - start);

        std::memcpy(buf, start, size);
        *(buf + size) = 0;

        cxt.AddOffset(size + 1);

        return 0;
    }

    return -1;
}

//-------------------------------------------------------------------------
// destroyValue: Skip serialized data without decoding to object
// Purpose: Clean up resources when message sending fails (see task.inl)
// Strategy: Advance buffer pointer without modifying the object parameter
//-------------------------------------------------------------------------

template <typename DECODER_TYPE>
std::int32_t runtime::destroyValue([[maybe_unused]] float& attr, DecodeContext& cxt) noexcept
{
    // Skip sizeof(float) bytes in the buffer
    if (RUNTIME_CORE_LIKELY(cxt.getCurBufLen() >= sizeof(float)))
    {
        cxt.AddOffset(sizeof(float));
        return 0;
    }
    return -1;
}

template <typename DECODER_TYPE>
std::int32_t runtime::destroyValue([[maybe_unused]] double& attr, DecodeContext& cxt) noexcept
{
    if (RUNTIME_CORE_LIKELY(cxt.getCurBufLen() >= sizeof(double)))
    {
        cxt.AddOffset(sizeof(double));
        return 0;
    }
    return -1;
}

template <typename DECODER_TYPE>
std::int32_t runtime::destroyValue([[maybe_unused]] std::uint64_t& attr, DecodeContext& cxt) noexcept
{
    if (RUNTIME_CORE_LIKELY(cxt.getCurBufLen() >= sizeof(std::uint64_t)))
    {
        cxt.AddOffset(sizeof(std::uint64_t));
        return 0;
    }
    return -1;
}

template <typename DECODER_TYPE>
std::int32_t runtime::destroyValue([[maybe_unused]] std::int64_t& attr, DecodeContext& cxt) noexcept
{
    if (RUNTIME_CORE_LIKELY(cxt.getCurBufLen() >= sizeof(std::int64_t)))
    {
        cxt.AddOffset(sizeof(std::int64_t));
        return 0;
    }
    return -1;
}

template <typename DECODER_TYPE>
std::int32_t runtime::destroyValue([[maybe_unused]] std::uint32_t& attr, DecodeContext& cxt) noexcept
{
    if (RUNTIME_CORE_LIKELY(cxt.getCurBufLen() >= sizeof(std::uint32_t)))
    {
        cxt.AddOffset(sizeof(std::uint32_t));
        return 0;
    }
    return -1;
}

template <typename DECODER_TYPE>
std::int32_t runtime::destroyValue([[maybe_unused]] std::int32_t& attr, DecodeContext& cxt) noexcept
{
    if (RUNTIME_CORE_LIKELY(cxt.getCurBufLen() >= sizeof(std::int32_t)))
    {
        cxt.AddOffset(sizeof(std::int32_t));
        return 0;
    }
    return -1;
}

template <typename DECODER_TYPE>
std::int32_t runtime::destroyValue([[maybe_unused]] std::uint16_t& attr, DecodeContext& cxt) noexcept
{
    if (RUNTIME_CORE_LIKELY(cxt.getCurBufLen() >= sizeof(std::uint16_t)))
    {
        cxt.AddOffset(sizeof(std::uint16_t));
        return 0;
    }
    return -1;
}

template <typename DECODER_TYPE>
std::int32_t runtime::destroyValue([[maybe_unused]] std::int16_t& attr, DecodeContext& cxt) noexcept
{
    if (RUNTIME_CORE_LIKELY(cxt.getCurBufLen() >= sizeof(std::int16_t)))
    {
        cxt.AddOffset(sizeof(std::int16_t));
        return 0;
    }
    return -1;
}

template <typename DECODER_TYPE>
std::int32_t runtime::destroyValue([[maybe_unused]] std::uint8_t& attr, DecodeContext& cxt) noexcept
{
    if (RUNTIME_CORE_LIKELY(cxt.getCurBufLen() >= 1))
    {
        cxt.AddOffset(1);
        return 0;
    }
    return -1;
}

template <typename DECODER_TYPE>
std::int32_t runtime::destroyValue([[maybe_unused]] std::int8_t& attr, DecodeContext& cxt) noexcept
{
    if (RUNTIME_CORE_LIKELY(cxt.getCurBufLen() >= 1))
    {
        cxt.AddOffset(1);
        return 0;
    }
    return -1;
}

template <typename DECODER_TYPE>
std::int32_t runtime::destroyValue([[maybe_unused]] char& attr, DecodeContext& cxt) noexcept
{
    if (RUNTIME_CORE_LIKELY(cxt.getCurBufLen() >= 1))
    {
        cxt.AddOffset(1);
        return 0;
    }
    return -1;
}

template <typename DECODER_TYPE>
std::int32_t runtime::destroyValue([[maybe_unused]] bool& attr, DecodeContext& cxt) noexcept
{
    if (RUNTIME_CORE_LIKELY(cxt.getCurBufLen() >= sizeof(bool)))
    {
        cxt.AddOffset(sizeof(bool));
        return 0;
    }
    return -1;
}

template <typename DECODER_TYPE>
std::int32_t runtime::destroyValue([[maybe_unused]] char* buf, DecodeContext& cxt) noexcept
{
    const char* start = cxt.getCurBuf();
    const char* end = cxt.End();
    const char* p = start;

    while (p < end)
    {
        if (!(*p))
        {
            break;
        }
        ++p;
    }

    if (p < end)
    {
        cxt.AddOffset(static_cast<std::uint32_t>(p - start) + 1);

        return 0;
    }

    return -1;
}

template <typename DECODER_TYPE, typename T>
std::int32_t runtime::destroyValue([[maybe_unused]] T*& p, DecodeContext& cxt) noexcept
{
    if (RUNTIME_CORE_LIKELY(cxt.getCurBufLen() >= sizeof(T*)))
    {
        cxt.AddOffset(sizeof(T*));
        return 0;
    }

    return -1;
}

template <typename DECODER_TYPE, typename T>
std::int32_t runtime::destroyValue([[maybe_unused]] T& t, DecodeContext& cxt) noexcept
{
    return t.template destroyValue<DECODER_TYPE>(cxt);
}

template <typename DECODER_TYPE>
inline std::int32_t runtime::destroyValue(RuntimeString& str, DecodeContext& cxt) noexcept
{
    return runtime::DestroyString<DECODER_TYPE>(str, cxt);
}

template <typename DECODER_TYPE>
inline std::int32_t runtime::destroyValue(RuntimeStringView& str, DecodeContext& cxt) noexcept
{
    return runtime::DestroyString<DECODER_TYPE>(str, cxt);
}

template <typename DECODER_TYPE, typename T>
std::int32_t runtime::destroyValue(std::list<T>& rList, DecodeContext& cxt) noexcept
{
    return runtime::DestroyList<DECODER_TYPE, T, std::list>(rList, cxt);
}

template <typename DECODER_TYPE, typename BYTE>
std::int32_t runtime::DestroyBuffer([[maybe_unused]] BYTE* buf, const std::uint32_t size, DecodeContext& cxt) noexcept
{
    // Zero-length is valid: nothing to destroy and no offset advance
    if (RUNTIME_CORE_UNLIKELY(size == 0))
    {
        return 0;
    }

    if (cxt.getCurBufLen() >= size)
    {
        cxt.AddOffset(size);

        return 0;
    }

    return -1;
}

template <typename DECODER_TYPE, typename STRING_TYPE>
std::int32_t runtime::DestroyString([[maybe_unused]] STRING_TYPE& str, DecodeContext& cxt) noexcept
{
    std::uint32_t size;

    if (runtime::DecodeInteger<DECODER_TYPE>(size, cxt))
    {
        return -1;
    }

    if (size > 0)
    {
        if (cxt.getCurBufLen() >= size)
        {
            cxt.AddOffset(size);

            return 0;
        }
        return -1;
    }

    return 0;
}

template <typename DECODER_TYPE, typename T, template <typename...> typename LIST>
std::int32_t runtime::DestroyList([[maybe_unused]] LIST<T>& rList, DecodeContext& cxt) noexcept
{
    std::uint32_t num;

    if (RUNTIME_CORE_UNLIKELY(runtime::DecodeInteger<DECODER_TYPE>(num, cxt)))
    {
        return -1;
    }

    for (std::uint32_t i = 0; i < num; ++i)
    {
        if (T t; runtime::destroyValue<DECODER_TYPE>(t, cxt))
        {
            return -1;
        }
    }

    return 0;
}

template <typename T, typename ENCODER>
[[nodiscard]] std::int32_t runtime::encodeMessageImpl(T& t, char*& msgBuf, std::size_t& msgBufLen) noexcept
{
    msgBufLen = 0;
    t.getSerializedSize(msgBufLen);

    msgBuf = static_cast<char*>(RUNTIME_CORE_SIZE_MALLOC(msgBufLen));
    if (RUNTIME_CORE_LIKELY(msgBuf))
    {
        t.template encodeValue<ENCODER>(msgBuf);
        msgBuf -= msgBufLen;

        return 0;
    }

    return -1;
}

template <typename T>
[[nodiscard]] inline std::int32_t runtime::encodeMessage(T& t, char*& msgBuf, std::size_t& msgBufLen) noexcept
{
    return encodeMessageImpl<T, NetItemEncoder>(t, msgBuf, msgBufLen);
}

template <typename T>
[[nodiscard]] inline std::int32_t runtime::encodeHostMessage(T& t, char*& msgBuf, std::size_t& msgBufLen) noexcept
{
    return encodeMessageImpl<T, HostItemEncoder>(t, msgBuf, msgBufLen);
}

template <typename T, typename ENCODER>
std::size_t runtime::encodeMessageImpl(T& t, char* msgBuf) noexcept
{
    RUNTIME_CORE_ASSERT(nullptr != msgBuf);
    std::size_t size = 0;

    t.getSerializedSize(size);
    t.template encodeValue<ENCODER>(msgBuf);

    return size;
}

template <typename T>
inline std::size_t runtime::encodeMessage(T& t, char* msgBuf) noexcept
{
    return encodeMessageImpl<T, NetItemEncoder>(t, msgBuf);
}

template <typename T>
inline std::size_t runtime::encodeHostMessage(T& t, char* msgBuf) noexcept
{
    return encodeMessageImpl<T, HostItemEncoder>(t, msgBuf);
}

template <typename T>
[[nodiscard]] std::int32_t runtime::decodeMessage(T& t, const char* msg, const std::size_t msgBufLen) noexcept
{
    RUNTIME_CORE_ASSERT(nullptr != msg);

    DecodeContext cxt(msg, msgBufLen);
    return t.template decodeValue<NetItemDecoder>(cxt);
}

template <typename T>
[[nodiscard]] std::int32_t runtime::decodeHostMessage(T& t, const char* msg, const std::size_t msgBufLen) noexcept
{
    RUNTIME_CORE_ASSERT(nullptr != msg);

    DecodeContext cxt(msg, msgBufLen);
    return t.template decodeValue<HostItemDecoder>(cxt);
}

template <typename T>
[[nodiscard]] std::int32_t runtime::decodeStrictMessage(T& t, const char* msg, const std::size_t msgBufLen) noexcept
{
    RUNTIME_CORE_ASSERT(nullptr != msg);

    DecodeContext cxt(msg, msgBufLen);
    if constexpr (std::is_default_constructible_v<T> && (std::is_move_assignable_v<T> || std::is_copy_assignable_v<T>))
    {
        T decoded{};
        if (decoded.template decodeValue<NetItemDecoder>(cxt) == 0 && cxt.getCurBufLen() == 0U)
        {
            t = std::move(decoded);
            return 0;
        }
        return -1;
    }
    else if constexpr (std::is_copy_constructible_v<T> && (std::is_move_assignable_v<T> || std::is_copy_assignable_v<T>))
    {
        T original(t);
        if (t.template decodeValue<NetItemDecoder>(cxt) == 0 && cxt.getCurBufLen() == 0U)
        {
            return 0;
        }
        t = std::move(original);
        return -1;
    }

    return (t.template decodeValue<NetItemDecoder>(cxt) == 0 && cxt.getCurBufLen() == 0U) ? 0 : -1;
}

template <typename T>
[[nodiscard]] std::int32_t runtime::decodeStrictHostMessage(T& t, const char* msg, const std::size_t msgBufLen) noexcept
{
    RUNTIME_CORE_ASSERT(nullptr != msg);

    DecodeContext cxt(msg, msgBufLen);
    if constexpr (std::is_default_constructible_v<T> && (std::is_move_assignable_v<T> || std::is_copy_assignable_v<T>))
    {
        T decoded{};
        if (decoded.template decodeValue<HostItemDecoder>(cxt) == 0 && cxt.getCurBufLen() == 0U)
        {
            t = std::move(decoded);
            return 0;
        }
        return -1;
    }
    else if constexpr (std::is_copy_constructible_v<T> && (std::is_move_assignable_v<T> || std::is_copy_assignable_v<T>))
    {
        T original(t);
        if (t.template decodeValue<HostItemDecoder>(cxt) == 0 && cxt.getCurBufLen() == 0U)
        {
            return 0;
        }
        t = std::move(original);
        return -1;
    }

    return (t.template decodeValue<HostItemDecoder>(cxt) == 0 && cxt.getCurBufLen() == 0U) ? 0 : -1;
}

template <typename T>
std::size_t runtime::getEncodedSize(T& t) noexcept
{
    std::size_t size = 0;

    t.getSerializedSize(size);
    return size;
}

template <typename T>
void runtime::encodeToString(RuntimeString& str, T& t) noexcept
{
    std::size_t size = 0;

    t.getSerializedSize(size);

    char* buf = str.PrepareBuffer(size);
    if (RUNTIME_CORE_UNLIKELY(!buf))
    {
        return;
    }

    t.template encodeValue<NetItemEncoder>(buf);
    str.CommitSize(size);
}

template <typename T>
std::int32_t runtime::encodeMessage(Message*& message, T& t) noexcept
{
    std::size_t size = 0;

    t.getSerializedSize(size);
    message = runtime::newMessage(size);
    if (message)
    {
        char* buf = message->getMsgBodyPtr();
        t.template encodeValue<NetItemEncoder>(buf);
        return 0;
    }

    return -1;
}

template <typename T, typename ALLOCATOR_TYPE>
std::int32_t runtime::encodeMessage(Message*& message, T& t, ALLOCATOR_TYPE& rAllocator) noexcept
{
    std::size_t size = 0;

    t.getSerializedSize(size);
    message = rAllocator.Allocate(size);
    if (message)
    {
        char* buf = message->getMsgBodyPtr();
        t.template encodeValue<NetItemEncoder>(buf);
        return 0;
    }

    return -1;
}

template <typename T>
inline std::int32_t runtime::decodeMessage(T& t, Message* message) noexcept
{
    RUNTIME_CORE_ASSERT(nullptr != message);

    DecodeContext cxt(message->getMsgBodyPtr(), message->getMsgBodyLen());
    return t.template decodeValue<NetItemDecoder>(cxt);
}

template <typename T>
inline std::int32_t runtime::decodeHostMessage(T& t, Message* message) noexcept
{
    RUNTIME_CORE_ASSERT(nullptr != message);

    DecodeContext cxt(message->getMsgBodyPtr(), message->getMsgBodyLen());
    return t.template decodeValue<HostItemDecoder>(cxt);
}

template <typename T>
inline std::int32_t runtime::decodeStrictMessage(T& t, Message* message) noexcept
{
    RUNTIME_CORE_ASSERT(nullptr != message);

    DecodeContext cxt(message->getMsgBodyPtr(), message->getMsgBodyLen());
    if constexpr (std::is_default_constructible_v<T> && (std::is_move_assignable_v<T> || std::is_copy_assignable_v<T>))
    {
        T decoded{};
        if (decoded.template decodeValue<NetItemDecoder>(cxt) == 0 && cxt.getCurBufLen() == 0U)
        {
            t = std::move(decoded);
            return 0;
        }
        return -1;
    }
    else if constexpr (std::is_copy_constructible_v<T> && (std::is_move_assignable_v<T> || std::is_copy_assignable_v<T>))
    {
        T original(t);
        if (t.template decodeValue<NetItemDecoder>(cxt) == 0 && cxt.getCurBufLen() == 0U)
        {
            return 0;
        }
        t = std::move(original);
        return -1;
    }

    return (t.template decodeValue<NetItemDecoder>(cxt) == 0 && cxt.getCurBufLen() == 0U) ? 0 : -1;
}

template <typename T>
inline std::int32_t runtime::decodeStrictHostMessage(T& t, Message* message) noexcept
{
    RUNTIME_CORE_ASSERT(nullptr != message);

    DecodeContext cxt(message->getMsgBodyPtr(), message->getMsgBodyLen());
    if constexpr (std::is_default_constructible_v<T> && (std::is_move_assignable_v<T> || std::is_copy_assignable_v<T>))
    {
        T decoded{};
        if (decoded.template decodeValue<HostItemDecoder>(cxt) == 0 && cxt.getCurBufLen() == 0U)
        {
            t = std::move(decoded);
            return 0;
        }
        return -1;
    }
    else if constexpr (std::is_copy_constructible_v<T> && (std::is_move_assignable_v<T> || std::is_copy_assignable_v<T>))
    {
        T original(t);
        if (t.template decodeValue<HostItemDecoder>(cxt) == 0 && cxt.getCurBufLen() == 0U)
        {
            return 0;
        }
        t = std::move(original);
        return -1;
    }

    return (t.template decodeValue<HostItemDecoder>(cxt) == 0 && cxt.getCurBufLen() == 0U) ? 0 : -1;
}

template <typename T>
void runtime::destroyEncodedValue(T& t, Message* message) noexcept
{
    RUNTIME_CORE_ASSERT(nullptr != message);

    DecodeContext cxt(message->getMsgBodyPtr(), message->getMsgBodyLen());
    t.template destroyValue<NetItemDecoder>(cxt);
}
