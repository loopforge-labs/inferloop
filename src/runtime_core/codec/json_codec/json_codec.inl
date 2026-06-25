// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cassert>
#include <charconv>
#include <new>
#include <optional>
#include <string>
#include <vector>

namespace runtime::detail
{
    template <typename U, typename = void>
    struct JsonBindTraits : std::false_type {};

    template <typename U>
    struct JsonBindTraits<U, std::void_t<decltype(std::declval<U&>().JsonBind(std::declval<SJsonWriter*>()))>>
        : std::true_type
    {
        using return_type = decltype(std::declval<U&>().JsonBind(std::declval<SJsonWriter*>()));
    };
} // namespace runtime::detail

// ─── JsonEncode ──────────────────────────────────────────────────────────────

template <typename T>
runtime::SJsonWriter* runtime::JsonEncode(T& rCode,
                                            const char*  pszLocalName,
                                            const std::size_t nLocalNameLen) noexcept
{
    SJsonWriter* pJsonWriter = CreateJsonWriter();
    if (pJsonWriter)
    {
        if (JsonBindAttr(rCode, pszLocalName, nLocalNameLen, pJsonWriter) != 0)
        {
            JsonWriterFree(pJsonWriter);
            return nullptr;
        }
    }
    return pJsonWriter;
}

template <typename T>
std::int32_t runtime::JsonEncode(std::string& str, T& rCode) noexcept
{
    SJsonWriter* pJsonWriter = runtime::JsonEncode(rCode);
    if (pJsonWriter)
    {
        str.assign(pJsonWriter->m_pBuffer, pJsonWriter->m_nCurrentPos);
        JsonWriterFree(pJsonWriter);
        return 0;
    }
    return -1;
}

template <typename T>
runtime::SJsonWriter* runtime::JsonEncode(T& rCode) noexcept
{
    SJsonWriter* pJsonWriter = CreateJsonWriter();
    if (pJsonWriter)
    {
        if (JsonBindAttr(rCode, pJsonWriter) != 0)
        {
            JsonWriterFree(pJsonWriter);
            return nullptr;
        }
    }
    return pJsonWriter;
}

template <typename T>
runtime::SJsonWriter* runtime::JsonEncodeEx(T& rCode) noexcept
{
    SJsonWriter* pJsonWriter = CreateJsonWriter();
    if (pJsonWriter)
    {
        if (JsonBindAttr(rCode, pJsonWriter) != 0)
        {
            JsonWriterFree(pJsonWriter);
            return nullptr;
        }
        if (JsonWriteBuffer('\0', pJsonWriter))
        {
            JsonWriterFree(pJsonWriter);
            return nullptr;
        }
    }
    return pJsonWriter;
}

// ─── JsonDecode from SJsonReader ─────────────────────────────────────────────

template <typename T>
inline std::int32_t runtime::JsonDecode(T& rCode, SJsonReader* pJsonReader) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(!pJsonReader)) { return -1; }

    const std::int32_t nextToken = JsonAdvanceAndReadNextToken(pJsonReader);
    switch (nextToken)
    {
        case EN_TOKEN_ARRAY_BEGIN:
        case EN_TOKEN_OBJECT_BEGIN:
        case EN_TOKEN_STRING:
        case EN_TOKEN_NUMBER:
        case EN_TOKEN_BOOLEAN:
            if constexpr (std::is_default_constructible_v<T>
                       && (std::is_move_assignable_v<T> || std::is_copy_assignable_v<T>))
            {
                T decoded{};
                const std::int32_t nRes = JsonBindAttr(decoded, pJsonReader);
                if (nRes == K_JSON_DECODE_RESULT_OK)
                    rCode = std::move(decoded);
                return nRes;
            }
            return JsonBindAttr(rCode, pJsonReader);

        case EN_TOKEN_NULL:
            if (JsonReaderGetNull(pJsonReader) != 0) { return -1; }
            if constexpr (std::is_default_constructible_v<T>)
                rCode = T{};
            else
                return -1;
            return 0;

        default:
            return -1;
    }
}

template <typename T>
std::int32_t runtime::JsonDecode(T& rCode, char* buffer, const std::size_t Size) noexcept
{
    SJsonReader* pJsonReader = CreateJsonReader(buffer, Size);
    if (!pJsonReader) { return -1; }

    const auto hasTrailingNonSpace = [buffer, Size, pJsonReader]() noexcept
    {
        std::size_t pos = pJsonReader->m_nCurrentPos;
        while (pos < Size)
        {
            const char c = buffer[pos];
            if (c != ' ' && c != '\t' && c != '\r' && c != '\n') { return true; }
            ++pos;
        }
        return false;
    };

    std::int32_t nRes = K_JSON_DECODE_RESULT_ERROR;
    if constexpr (std::is_default_constructible_v<T>
               && (std::is_move_assignable_v<T> || std::is_copy_assignable_v<T>))
    {
        T decoded{};
        nRes = JsonDecode(decoded, pJsonReader);
        if (nRes == K_JSON_DECODE_RESULT_OK && !hasTrailingNonSpace())
            rCode = std::move(decoded);
        else if (nRes == K_JSON_DECODE_RESULT_OK)
            nRes = K_JSON_DECODE_RESULT_ERROR;
    }
    else
    {
        nRes = JsonDecode(rCode, pJsonReader);
        if (nRes == K_JSON_DECODE_RESULT_OK && hasTrailingNonSpace())
            nRes = K_JSON_DECODE_RESULT_ERROR;
    }

    JsonReaderFree(pJsonReader);
    return (nRes != K_JSON_DECODE_RESULT_OK) ? -1 : 0;
}

template <typename T>
inline std::int32_t runtime::JsonDecode(T& rCode, std::string& str) noexcept
{
    return runtime::JsonDecode(rCode, str.data(), str.size());
}

// ─── JsonBindAttr write: field-name + value ───────────────────────────────────

template <typename T>
inline std::int32_t runtime::JsonBindAttr(T& rAttr,
                                            const char*       pszLocalName,
                                            const std::size_t nLocalNameLen,
                                            SJsonWriter*      pJsonWriter) noexcept
{
    if (JsonWriterWriteName(pszLocalName, nLocalNameLen, pJsonWriter) != 0) { return -1; }
    if (runtime::JsonBindAttr(rAttr, pJsonWriter) != 0)                     { return -1; }
    if (JsonWriterWriteComma(pJsonWriter) != 0)                              { return -1; }
    return 0;
}

// std::optional write
template <typename T>
inline std::int32_t runtime::JsonBindAttr(std::optional<T>& rAttr,
                                            const char*        pszLocalName,
                                            const std::size_t  nLocalNameLen,
                                            SJsonWriter*       pJsonWriter) noexcept
{
    if (rAttr.has_value())
        return runtime::JsonBindAttr(*rAttr, pszLocalName, nLocalNameLen, pJsonWriter);
    return 0;
}

// struct write: wraps in { … }
template <typename T>
inline std::int32_t runtime::JsonBindAttr(T& rAttr, SJsonWriter* pJsonWriter) noexcept
{
    using Traits = detail::JsonBindTraits<T>;
    static_assert(Traits::value, "T must provide JsonBind(SJsonWriter*)");

    if (JsonWriterWriteStartToken(pJsonWriter) != 0) { return -1; }

    if constexpr (Traits::value)
    {
        using Ret = typename Traits::return_type;
        if constexpr (std::is_void_v<Ret>)
        {
            rAttr.JsonBind(pJsonWriter);
        }
        else if constexpr (std::is_same_v<std::decay_t<Ret>, bool>)
        {
            if (!rAttr.JsonBind(pJsonWriter)) { return -1; }
        }
        else
        {
            if (static_cast<std::int32_t>(rAttr.JsonBind(pJsonWriter)) != 0) { return -1; }
        }
    }

    if (JsonWriterWriteEndToken(pJsonWriter) != 0) { return -1; }
    return 0;
}

// std::vector write
template <typename T>
inline std::int32_t runtime::JsonBindAttr(std::vector<T>& rAttr, SJsonWriter* pJsonWriter) noexcept
{
    return runtime::ListJsonBindAttr<T, std::vector>(rAttr, pJsonWriter);
}

template <typename T, template <typename...> typename LIST>
std::int32_t runtime::ListJsonBindAttr(LIST<T>& lst, SJsonWriter* pJsonWriter) noexcept
{
    if (JsonWriterWriteArrayStartToken(pJsonWriter) != 0) { return -1; }

    bool first = true;
    for (auto& item : lst)
    {
        if (!first)
        {
            if (JsonWriterWriteComma(pJsonWriter) != 0) { return -1; }
        }
        first = false;
        if (runtime::JsonBindAttr(item, pJsonWriter) != 0) { return -1; }
    }

    if (JsonWriterWriteArrayEndToken(pJsonWriter) != 0) { return -1; }
    return 0;
}

template <typename T>
inline std::int32_t runtime::JsonBindAttrImpi(T& rAttr, SJsonWriter* pJsonWriter) noexcept
{
    std::array<char, 32> buf{};
    auto [p, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), rAttr);
    if (ec != std::errc()) { return -1; }
    return JsonWriteBuffer(buf.data(), static_cast<std::size_t>(p - buf.data()), pJsonWriter);
}

// ─── JsonBindAttr read: SJsonReader → T ──────────────────────────────────────

// std::optional read
template <typename T>
std::int32_t runtime::JsonBindAttr(std::optional<T>& rAttr,
                                    const char*        pszLocalName,
                                    const std::size_t  nLocalNameLen,
                                    SJsonReader*       pJsonReader) noexcept
{
    T inner{};
    const std::int32_t nRes = runtime::JsonBindAttr(inner, pszLocalName, nLocalNameLen, pJsonReader);
    if (nRes == K_JSON_DECODE_RESULT_OK)
        rAttr = std::move(inner);
    else
        rAttr = std::nullopt;
    return nRes;
}

template <typename T>
std::int32_t runtime::JsonBindAttr(T& rAttr,
                                    const char*        pszLocalName,
                                    const std::size_t  nLocalNameLen,
                                    SJsonReader*       pJsonReader) noexcept
{
    if (pszLocalName && nLocalNameLen > 0)
    {
        if (RUNTIME_CORE_UNLIKELY(EN_TOKEN_MEMBER_ASSIGN != JsonReaderNextToken(pJsonReader)))
            return K_JSON_DECODE_RESULT_ERROR;

        const std::int32_t nextTok = JsonAdvanceAndReadNextToken(pJsonReader);
        if (EN_TOKEN_NULL == nextTok && 0 == JsonReaderGetNull(pJsonReader))
        {
            if constexpr (std::is_default_constructible_v<T>) { rAttr = T{}; }
            return K_JSON_DECODE_RESULT_OK;
        }

        return runtime::JsonBindAttr(rAttr, pJsonReader);
    }
    return runtime::JsonBindAttr(rAttr, pJsonReader);
}

template <typename T>
std::int32_t runtime::JsonBindAttr(T& rAttr, SJsonReader* pJsonReader) noexcept
{
    using Traits = detail::JsonBindTraits<T>;
    static_assert(Traits::value, "T must provide JsonBind(SJsonWriter*)");

    if (RUNTIME_CORE_UNLIKELY(EN_TOKEN_OBJECT_BEGIN != JsonReaderNextToken(pJsonReader)))
        return K_JSON_DECODE_RESULT_ERROR;

    rAttr.JsonBind();  // reset fields to default

    SJsonBuf nameBuf;
    std::int32_t nRes;
    constexpr std::size_t kAttrCount = static_cast<std::size_t>(T::EN_JSON_BIND_ATTR_NUM);
    std::array<bool, kAttrCount == 0 ? 1 : kAttrCount> flags{};
    std::fill_n(flags.data(), kAttrCount, true);

    while (true)
    {
        nRes = JsonAdvanceAndReadNextToken(pJsonReader);
        if (EN_TOKEN_OBJECT_END == nRes)
        {
            static_cast<void>(JsonReaderNextToken(pJsonReader));
            break;
        }
        if (RUNTIME_CORE_UNLIKELY(EN_TOKEN_ERR == nRes))
        {
            return K_JSON_DECODE_RESULT_ERROR;
        }
        if (RUNTIME_CORE_UNLIKELY(JsonReaderGetName(nameBuf, pJsonReader)))
        {
            return K_JSON_DECODE_RESULT_ERROR;
        }
        if (rAttr.JsonBind(pJsonReader, nameBuf, flags.data()))
        {
            JSON_CODEC_FORWARD_CALL(runtime::SkipNode(pJsonReader));
        }
    }

    if (RUNTIME_CORE_UNLIKELY(rAttr.CheckParam(flags.data())))
    {
        return K_JSON_DECODE_RESULT_ERROR;
    }

    return K_JSON_DECODE_RESULT_OK;
}

// std::vector read
template <typename T>
inline std::int32_t runtime::JsonBindAttr(std::vector<T>& rAttr, SJsonReader* pJsonReader) noexcept
{
    return runtime::ListJsonBindAttr<T, std::vector>(rAttr, pJsonReader);
}

template <typename T, template <typename...> typename LIST>
std::int32_t runtime::ListJsonBindAttr(LIST<T>& rAttr, SJsonReader* pJsonReader) noexcept
{
    rAttr.clear();

    std::int32_t nToken = JsonReaderNextToken(pJsonReader);
    if (EN_TOKEN_ARRAY_BEGIN != nToken) { return K_JSON_DECODE_RESULT_ERROR; }

    nToken = JsonAdvanceAndReadNextToken(pJsonReader);
    if (nToken == EN_TOKEN_ARRAY_END)
    {
        static_cast<void>(JsonReaderNextToken(pJsonReader));
        return K_JSON_DECODE_RESULT_OK;
    }

    while (nToken != EN_TOKEN_ERR)
    {
        T item{};
        JSON_CODEC_FORWARD_CALL(runtime::JsonBindAttr(item, pJsonReader));
        rAttr.push_back(std::move(item));

        nToken = JsonReaderNextToken(pJsonReader);
        if (EN_TOKEN_NEXT_ELEMENT == nToken)
        {
            nToken = JsonAdvanceAndReadNextToken(pJsonReader);
            continue;
        }
        if (EN_TOKEN_ARRAY_END == nToken)
        {
            return K_JSON_DECODE_RESULT_OK;
        }
        return K_JSON_DECODE_RESULT_ERROR;
    }

    return K_JSON_DECODE_RESULT_ERROR;
}

template <typename T>
std::int32_t runtime::NumberBindAttrImpi(T& rAttr, SJsonReader* pJsonReader) noexcept
{
    SJsonBuf buf;
    if (JsonReaderGetNumber(buf, pJsonReader) != 0) { return K_JSON_DECODE_RESULT_ERROR; }

    auto [ptr, ec] = std::from_chars(buf.m_pBuf, buf.m_pBuf + buf.m_nLen, rAttr);
    return (ec == std::errc()) ? K_JSON_DECODE_RESULT_OK : K_JSON_DECODE_RESULT_ERROR;
}

// Numeric read overloads
inline std::int32_t runtime::JsonBindAttr(std::int8_t& rAttr,   SJsonReader* p) noexcept { return NumberBindAttrImpi(rAttr, p); }
inline std::int32_t runtime::JsonBindAttr(std::int16_t& rAttr,  SJsonReader* p) noexcept { return NumberBindAttrImpi(rAttr, p); }
inline std::int32_t runtime::JsonBindAttr(std::int32_t& rAttr,  SJsonReader* p) noexcept { return NumberBindAttrImpi(rAttr, p); }
inline std::int32_t runtime::JsonBindAttr(std::int64_t& rAttr,  SJsonReader* p) noexcept { return NumberBindAttrImpi(rAttr, p); }
inline std::int32_t runtime::JsonBindAttr(std::uint8_t& rAttr,  SJsonReader* p) noexcept { return NumberBindAttrImpi(rAttr, p); }
inline std::int32_t runtime::JsonBindAttr(std::uint16_t& rAttr, SJsonReader* p) noexcept { return NumberBindAttrImpi(rAttr, p); }
inline std::int32_t runtime::JsonBindAttr(std::uint32_t& rAttr, SJsonReader* p) noexcept { return NumberBindAttrImpi(rAttr, p); }
inline std::int32_t runtime::JsonBindAttr(std::uint64_t& rAttr, SJsonReader* p) noexcept { return NumberBindAttrImpi(rAttr, p); }
inline std::int32_t runtime::JsonBindAttr(float& rAttr,         SJsonReader* p) noexcept { return NumberBindAttrImpi(rAttr, p); }
inline std::int32_t runtime::JsonBindAttr(double& rAttr,        SJsonReader* p) noexcept { return NumberBindAttrImpi(rAttr, p); }

// ─── CheckParamExist ──────────────────────────────────────────────────────────

template <typename T>
std::int32_t runtime::CheckParamExist(T& rAttr, const bool nFlag) noexcept
{
    if (nFlag) { return -1; }
    (void)rAttr;
    return 0;
}

template <typename T>
inline std::int32_t runtime::CheckParamExist(std::optional<T>& rAttr, const bool /*nFlag*/) noexcept
{
    (void)rAttr;
    return 0;  // optional fields never fail validation
}

// ─── JsonBindAttr init overloads ─────────────────────────────────────────────

template <typename T>
inline std::int32_t runtime::JsonBindAttr(T& rAttr) noexcept
{
    using Traits = detail::JsonBindTraits<T>;
    static_assert(Traits::value, "T must provide JsonBind()");
    rAttr.JsonBind();
    return 0;
}

template <typename T>
inline std::int32_t runtime::JsonBindAttr(std::optional<T>& rAttr) noexcept
{
    rAttr = std::nullopt;
    return 0;
}

template <typename T>
inline std::int32_t runtime::JsonBindAttr(std::vector<T>& rAttr) noexcept
{
    rAttr.clear();
    return 0;
}
