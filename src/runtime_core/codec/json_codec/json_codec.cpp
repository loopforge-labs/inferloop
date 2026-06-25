// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <array>
#include <charconv>
#include <cstring>

#include "runtime_core/codec/json_codec/json_codec.h"
#include "runtime_core/log.h"

std::int32_t runtime::SkipNode(SJsonReader* pJsonReader) noexcept
{
    std::int32_t nRes = JsonReaderNextToken(pJsonReader);
    if (RUNTIME_CORE_LIKELY(EN_TOKEN_MEMBER_ASSIGN == nRes))
    {
        nRes = JsonAdvanceAndReadNextToken(pJsonReader);
        switch (nRes)
        {
            case EN_TOKEN_OBJECT_BEGIN:
                JSON_CODEC_FORWARD_CALL(runtime::SkipObject(pJsonReader));
                break;
            case EN_TOKEN_ARRAY_BEGIN:
                JSON_CODEC_FORWARD_CALL(runtime::SkipArray(pJsonReader));
                break;
            case EN_TOKEN_STRING:
            {
                SJsonBuf sValue;
                JSON_CODEC_FORWARD_CALL(JsonReaderGetString(sValue, pJsonReader));
                break;
            }
            case EN_TOKEN_NUMBER:
            {
                SJsonBuf buffer;
                JSON_CODEC_FORWARD_CALL(JsonReaderGetNumber(buffer, pJsonReader));
                break;
            }
            case EN_TOKEN_BOOLEAN:
            {
                bool bValue;
                JSON_CODEC_FORWARD_CALL(JsonReaderGetBoolean(bValue, pJsonReader));
                break;
            }
            case EN_TOKEN_NULL:
                JSON_CODEC_FORWARD_CALL(JsonReaderGetNull(pJsonReader));
                break;
            default:
                return K_JSON_DECODE_RESULT_ERROR;
        }
        return K_JSON_DECODE_RESULT_OK;
    }
    return K_JSON_DECODE_RESULT_ERROR;
}

std::int32_t runtime::SkipObject(SJsonReader* pJsonReader) noexcept
{
    std::int32_t nToken = 0;
    std::int32_t nRes = JsonReaderNextToken(pJsonReader);
    while (EN_TOKEN_ERR != nRes)
    {
        if (EN_TOKEN_OBJECT_BEGIN == nRes)      { ++nToken; }
        else if (EN_TOKEN_OBJECT_END == nRes)   { --nToken; }
        if (!nToken) { return K_JSON_DECODE_RESULT_OK; }
        nRes = JsonReaderNextToken(pJsonReader);
    }
    return K_JSON_DECODE_RESULT_ERROR;
}

std::int32_t runtime::SkipArray(SJsonReader* pJsonReader) noexcept
{
    std::int32_t nToken = 0;
    std::int32_t nRes = JsonReaderNextToken(pJsonReader);
    while (EN_TOKEN_ERR != nRes)
    {
        if (EN_TOKEN_ARRAY_BEGIN == nRes)      { ++nToken; }
        else if (EN_TOKEN_ARRAY_END == nRes)   { --nToken; }
        if (!nToken) { return K_JSON_DECODE_RESULT_OK; }
        nRes = JsonReaderNextToken(pJsonReader);
    }
    return K_JSON_DECODE_RESULT_ERROR;
}

// ─── JsonBindAttr init (set to default) ──────────────────────────────────────

std::int32_t runtime::JsonBindAttr(RuntimeString& rAttr) noexcept   { rAttr.Clear(); return 0; }
std::int32_t runtime::JsonBindAttr(RuntimeStringView& rAttr) noexcept { rAttr.Clear(); return 0; }
std::int32_t runtime::JsonBindAttr(std::string& rAttr) noexcept     { rAttr.clear(); return 0; }
std::int32_t runtime::JsonBindAttr(std::int8_t& rAttr) noexcept     { rAttr = 0; return 0; }
std::int32_t runtime::JsonBindAttr(std::int16_t& rAttr) noexcept    { rAttr = 0; return 0; }
std::int32_t runtime::JsonBindAttr(std::int32_t& rAttr) noexcept    { rAttr = 0; return 0; }
std::int32_t runtime::JsonBindAttr(std::int64_t& rAttr) noexcept    { rAttr = 0; return 0; }
std::int32_t runtime::JsonBindAttr(std::uint8_t& rAttr) noexcept    { rAttr = 0; return 0; }
std::int32_t runtime::JsonBindAttr(std::uint16_t& rAttr) noexcept   { rAttr = 0; return 0; }
std::int32_t runtime::JsonBindAttr(std::uint32_t& rAttr) noexcept   { rAttr = 0; return 0; }
std::int32_t runtime::JsonBindAttr(std::uint64_t& rAttr) noexcept   { rAttr = 0; return 0; }
std::int32_t runtime::JsonBindAttr(float& rAttr) noexcept           { rAttr = 0.0f; return 0; }
std::int32_t runtime::JsonBindAttr(double& rAttr) noexcept          { rAttr = 0.0; return 0; }
std::int32_t runtime::JsonBindAttr(bool& rAttr) noexcept            { rAttr = false; return 0; }

// ─── JsonBindAttr write (T → SJsonWriter) ────────────────────────────────────

std::int32_t runtime::JsonBindAttr(RuntimeString& rAttr, SJsonWriter* pJsonWriter) noexcept
{
    return JsonWriterWriteString(rAttr.c_str(), rAttr.size(), pJsonWriter);
}

std::int32_t runtime::JsonBindAttr(RuntimeStringView& rAttr, SJsonWriter* pJsonWriter) noexcept
{
    return JsonWriterWriteString(rAttr.data(), rAttr.size(), pJsonWriter);
}

std::int32_t runtime::JsonBindAttr(std::string& rAttr, SJsonWriter* pJsonWriter) noexcept
{
    return JsonWriterWriteString(rAttr.data(), rAttr.size(), pJsonWriter);
}

std::int32_t runtime::JsonBindAttr(std::int8_t rAttr, SJsonWriter* pJsonWriter) noexcept
{
    std::array<char, 8> buf{};
    auto [p, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), rAttr);
    if (ec != std::errc()) { return K_JSON_DECODE_RESULT_ERROR; }
    return JsonWriteBuffer(buf.data(), static_cast<std::size_t>(p - buf.data()), pJsonWriter);
}

std::int32_t runtime::JsonBindAttr(std::int16_t rAttr, SJsonWriter* pJsonWriter) noexcept
{
    std::array<char, 8> buf{};
    auto [p, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), rAttr);
    if (ec != std::errc()) { return K_JSON_DECODE_RESULT_ERROR; }
    return JsonWriteBuffer(buf.data(), static_cast<std::size_t>(p - buf.data()), pJsonWriter);
}

std::int32_t runtime::JsonBindAttr(std::int32_t rAttr, SJsonWriter* pJsonWriter) noexcept
{
    std::array<char, 16> buf{};
    auto [p, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), rAttr);
    if (ec != std::errc()) { return K_JSON_DECODE_RESULT_ERROR; }
    return JsonWriteBuffer(buf.data(), static_cast<std::size_t>(p - buf.data()), pJsonWriter);
}

std::int32_t runtime::JsonBindAttr(std::int64_t rAttr, SJsonWriter* pJsonWriter) noexcept
{
    std::array<char, 24> buf{};
    auto [p, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), rAttr);
    if (ec != std::errc()) { return K_JSON_DECODE_RESULT_ERROR; }
    return JsonWriteBuffer(buf.data(), static_cast<std::size_t>(p - buf.data()), pJsonWriter);
}

std::int32_t runtime::JsonBindAttr(std::uint8_t rAttr, SJsonWriter* pJsonWriter) noexcept
{
    std::array<char, 8> buf{};
    auto [p, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), rAttr);
    if (ec != std::errc()) { return K_JSON_DECODE_RESULT_ERROR; }
    return JsonWriteBuffer(buf.data(), static_cast<std::size_t>(p - buf.data()), pJsonWriter);
}

std::int32_t runtime::JsonBindAttr(std::uint16_t rAttr, SJsonWriter* pJsonWriter) noexcept
{
    std::array<char, 8> buf{};
    auto [p, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), rAttr);
    if (ec != std::errc()) { return K_JSON_DECODE_RESULT_ERROR; }
    return JsonWriteBuffer(buf.data(), static_cast<std::size_t>(p - buf.data()), pJsonWriter);
}

std::int32_t runtime::JsonBindAttr(std::uint32_t rAttr, SJsonWriter* pJsonWriter) noexcept
{
    std::array<char, 16> buf{};
    auto [p, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), rAttr);
    if (ec != std::errc()) { return K_JSON_DECODE_RESULT_ERROR; }
    return JsonWriteBuffer(buf.data(), static_cast<std::size_t>(p - buf.data()), pJsonWriter);
}

std::int32_t runtime::JsonBindAttr(std::uint64_t rAttr, SJsonWriter* pJsonWriter) noexcept
{
    std::array<char, 24> buf{};
    auto [p, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), rAttr);
    if (ec != std::errc()) { return K_JSON_DECODE_RESULT_ERROR; }
    return JsonWriteBuffer(buf.data(), static_cast<std::size_t>(p - buf.data()), pJsonWriter);
}

std::int32_t runtime::JsonBindAttr(float rAttr, SJsonWriter* pJsonWriter) noexcept
{
    std::array<char, 32> buf{};
    auto [p, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), rAttr);
    if (ec != std::errc()) { return K_JSON_DECODE_RESULT_ERROR; }
    return JsonWriteBuffer(buf.data(), static_cast<std::size_t>(p - buf.data()), pJsonWriter);
}

std::int32_t runtime::JsonBindAttr(double rAttr, SJsonWriter* pJsonWriter) noexcept
{
    std::array<char, 32> buf{};
    auto [p, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), rAttr);
    if (ec != std::errc()) { return K_JSON_DECODE_RESULT_ERROR; }
    return JsonWriteBuffer(buf.data(), static_cast<std::size_t>(p - buf.data()), pJsonWriter);
}

std::int32_t runtime::JsonBindAttr(bool rAttr, SJsonWriter* pJsonWriter) noexcept
{
    return JsonWriterWriteBoolean(rAttr, pJsonWriter);
}

// ─── JsonBindAttr read (SJsonReader → T) ─────────────────────────────────────

std::int32_t runtime::JsonBindAttr(RuntimeString& rAttr, SJsonReader* pJsonReader) noexcept
{
    SJsonBuf buf;
    if (RUNTIME_CORE_UNLIKELY(JsonReaderGetString(buf, pJsonReader)))
    {
        return K_JSON_DECODE_RESULT_ERROR;
    }
    rAttr.Assign(buf.m_pBuf, buf.m_nLen);
    return K_JSON_DECODE_RESULT_OK;
}

std::int32_t runtime::JsonBindAttr(RuntimeStringView& rAttr, SJsonReader* pJsonReader) noexcept
{
    SJsonBuf buf;
    if (RUNTIME_CORE_UNLIKELY(JsonReaderGetString(buf, pJsonReader)))
    {
        return K_JSON_DECODE_RESULT_ERROR;
    }
    rAttr.Assign(buf.m_pBuf, buf.m_nLen);
    return K_JSON_DECODE_RESULT_OK;
}

std::int32_t runtime::JsonBindAttr(std::string& rAttr, SJsonReader* pJsonReader) noexcept
{
    SJsonBuf buf;
    if (RUNTIME_CORE_UNLIKELY(JsonReaderGetString(buf, pJsonReader)))
    {
        return K_JSON_DECODE_RESULT_ERROR;
    }
    rAttr.assign(buf.m_pBuf, buf.m_nLen);
    return K_JSON_DECODE_RESULT_OK;
}

std::int32_t runtime::JsonBindAttr(bool& rAttr, SJsonReader* pJsonReader) noexcept
{
    return JsonReaderGetBoolean(rAttr, pJsonReader);
}
