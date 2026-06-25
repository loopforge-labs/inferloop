// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/export.h"

namespace runtime
{
    constexpr std::size_t JSON_DEF_BUFFER_LEN = 1024;

    struct SJsonBuf
    {
        char* m_pBuf;
        std::size_t m_nLen;
    };

    enum : std::int32_t
    {
        EN_TOKEN_ERR = -1,
        EN_TOKEN_OBJECT_BEGIN,
        EN_TOKEN_OBJECT_END,
        EN_TOKEN_ARRAY_BEGIN,
        EN_TOKEN_ARRAY_END,
        EN_TOKEN_NEXT_ELEMENT,
        EN_TOKEN_MEMBER_ASSIGN,
        EN_TOKEN_STRING,
        EN_TOKEN_NUMBER,
        EN_TOKEN_BOOLEAN,
        EN_TOKEN_NULL,
        EN_TOKEN_OTHER
    };

    struct SJsonWriter
    {
        RUNTIME_CORE_EXPORT SJsonWriter() noexcept;

        char* m_pBuffer;
        std::size_t m_nBufferSize;
        std::size_t m_nCurrentPos;
    };

    struct SJsonReader
    {
        RUNTIME_CORE_EXPORT SJsonReader(char* buffer, std::size_t nSize) noexcept;

        char* m_pBuffer;
        std::size_t m_nBufferSize;
        std::size_t m_nCurrentPos;
        bool m_bHalfPackage;
    };

    std::int32_t JsonReadChar(SJsonReader* pJsonReader, const bool advance = true) noexcept;
    std::int32_t JsonNextChar(SJsonReader* pJsonReader) noexcept;
    std::int32_t JsonPeekChar(SJsonReader* pJsonReader) noexcept;
    [[nodiscard]] RUNTIME_CORE_EXPORT SJsonWriter* CreateJsonWriter() noexcept;
    [[nodiscard]] RUNTIME_CORE_EXPORT SJsonReader* CreateJsonReader(char* buffer, std::size_t nSize) noexcept;

    void JsonWriterFree(SJsonWriter* pJsonWriter) noexcept;
    void JsonReaderFree(SJsonReader* pJsonReader) noexcept;

    RUNTIME_CORE_EXPORT std::int32_t JsonWriterWriteStartToken(SJsonWriter* pJsonWriter) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonWriterWriteEndToken(SJsonWriter* pJsonWriter) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonWriterWriteArrayStartToken(SJsonWriter* pJsonWriter) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonWriterWriteArrayEndToken(SJsonWriter* pJsonWriter) noexcept;

    RUNTIME_CORE_EXPORT std::int32_t JsonWriterWriteName(const char* pszLocalName, std::size_t nLocalNameLen, SJsonWriter* pJsonWriter) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonWriterWriteString(const char* pszValue, std::size_t nValueLen, SJsonWriter* pJsonWriter) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonWriterWriteBoolean(const bool rValue, SJsonWriter* pJsonWriter) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonWriterWriteNull(SJsonWriter* pJsonWriter) noexcept;

    RUNTIME_CORE_EXPORT std::int32_t JsonWriterWriteComma(SJsonWriter* pJsonWriter) noexcept;

    std::int32_t EnLargeJsonWriter(SJsonWriter* pJsonWriter, std::size_t nNewSize) noexcept;

    RUNTIME_CORE_EXPORT std::int32_t JsonWriteBuffer(char c, SJsonWriter* pJsonWriter) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonWriteBuffer(const char* buff, std::size_t buff_len, SJsonWriter* pJsonWriter) noexcept;

    RUNTIME_CORE_EXPORT std::int32_t JsonReaderNextToken(SJsonReader* pJsonReader) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonAdvanceAndReadNextToken(SJsonReader* pJsonReader) noexcept;

    RUNTIME_CORE_EXPORT std::int32_t JsonReaderGetName(SJsonBuf& buffer, SJsonReader* pJsonReader) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonReaderGetString(SJsonBuf& buffer, SJsonReader* pJsonReader) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonReaderGetNumber(SJsonBuf& buffer, SJsonReader* pJsonReader) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonReaderGetBoolean(bool& rValue, SJsonReader* pJsonReader) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonReaderGetNull(SJsonReader* pJsonReader) noexcept;

    std::int32_t JsonGetTokenType(std::int32_t c) noexcept;
} // namespace runtime

#include "runtime_core/codec/json_codec/json_api.inl"