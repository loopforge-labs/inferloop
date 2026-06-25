// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdlib>

inline runtime::SJsonWriter* runtime::CreateJsonWriter() noexcept
{
    return new (std::nothrow) runtime::SJsonWriter();
}

inline runtime::SJsonReader* runtime::CreateJsonReader(char* buffer, const std::size_t nSize) noexcept
{
    return new (std::nothrow) runtime::SJsonReader(buffer, nSize);
}

inline void runtime::JsonReaderFree(SJsonReader* pJsonReader) noexcept
{
    delete pJsonReader;
}

inline void runtime::JsonWriterFree(SJsonWriter* pJsonWriter) noexcept
{
    if (pJsonWriter)
    {
        if (pJsonWriter->m_pBuffer)
        {
            std::free(pJsonWriter->m_pBuffer);
        }
        delete pJsonWriter;
    }
}

inline std::int32_t runtime::JsonWriterWriteStartToken(SJsonWriter* pJsonWriter) noexcept
{
    return JsonWriteBuffer('{', pJsonWriter);
}

inline std::int32_t runtime::JsonWriterWriteArrayStartToken(SJsonWriter* pJsonWriter) noexcept
{
    return JsonWriteBuffer('[', pJsonWriter);
}

inline std::int32_t runtime::JsonWriterWriteArrayEndToken(SJsonWriter* pJsonWriter) noexcept
{
    return JsonWriteBuffer(']', pJsonWriter);
}

inline std::int32_t runtime::JsonWriterWriteNull(SJsonWriter* pJsonWriter) noexcept
{
    return JsonWriteBuffer("null", 4, pJsonWriter);
}

inline std::int32_t runtime::JsonWriterWriteComma(SJsonWriter* pJsonWriter) noexcept
{
    return JsonWriteBuffer(',', pJsonWriter);
}

inline std::int32_t runtime::JsonNextChar(SJsonReader* pJsonReader) noexcept
{
    return JsonReadChar(pJsonReader, true);
}

inline std::int32_t runtime::JsonPeekChar(SJsonReader* pJsonReader) noexcept
{
    return JsonReadChar(pJsonReader, false);
}