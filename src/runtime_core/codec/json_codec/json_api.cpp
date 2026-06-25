// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cctype>
#include <cstring>
#include <new>
#include "runtime_core/log.h"
#include <cstdlib>
#include "runtime_core/comm_def.h"


#include "runtime_core/codec/json_codec/json_api.h"

namespace
{
    /**
     * @brief Check if a character is a whitespace in JSON context
     * @param c Character to check
     * @return true if the character is a whitespace (space, tab, newline, carriage return)
     */
    inline bool JsonIsSpace(const std::int32_t c) noexcept
    {
        return c == ' ' || c == '\t' || c == '\n' || c == '\r';
    }

    /**
     * @brief Check if a character is not a whitespace in JSON context
     * @param c Character to check
     * @return true if the character is not a whitespace
     */
    inline bool JsonIsNotSpace(const char c) noexcept
    {
        return c != ' ' && c != '\t' && c != '\n' && c != '\r';
    }

    /**
     * @brief Calculate the length of a JSON number in a buffer
     * @param buffer Pointer to the start of the potential number
     * @param nlen Available buffer length
     * @return Length of the valid JSON number, or 0 if invalid
     */
    std::size_t getJsonNumberLength(const char* buffer, const std::size_t nlen) noexcept
    {
        // Advance to the next token and check if it's a number
        std::size_t i = 0;

        // Skip optional leading negative sign
        if (i < nlen && buffer[i] == '-')
        {
            ++i;
        }

        // Validate and skip the integer part
        if (i < nlen && buffer[i] == '0')
        {
            i++; // leading zero must be followed by a non-digit (or end of buffer)
            if (i < nlen && ::isdigit(static_cast<unsigned char>(buffer[i])))
            {
                return 0; // invalid number format if '0' is followed by another digit
            }
        }
        else
        {
            if (i < nlen && ::isdigit(static_cast<unsigned char>(buffer[i])))
            {
                i++;
                while (i < nlen && ::isdigit(static_cast<unsigned char>(buffer[i])))
                {
                    i++;
                }
            }
            else
            {
                return 0; // no valid integer part found
            }
        }

        // Validate and skip the decimal part
        if (i < nlen && buffer[i] == '.')
        {
            i++;
            if (i < nlen && ::isdigit(static_cast<unsigned char>(buffer[i])))
            {
                i++;
                while (i < nlen && ::isdigit(static_cast<unsigned char>(buffer[i])))
                {
                    i++;
                }
            }
            else
            {
                return 0; // decimal point must be followed by at least one digit
            }
        }

        // Validate and skip the exponent part
        if (i < nlen && (buffer[i] == 'e' || buffer[i] == 'E'))
        {
            i++;
            if (i < nlen && (buffer[i] == '+' || buffer[i] == '-'))
            {
                i++;
            }
            if (i < nlen && ::isdigit(static_cast<unsigned char>(buffer[i])))
            {
                i++;
                while (i < nlen && ::isdigit(static_cast<unsigned char>(buffer[i])))
                {
                    i++;
                }
            }
            else
            {
                return 0; // exponent must have at least one digit after 'e' or 'E'
            }
        }

        return i; // Return the length of the number found
    }
} // namespace

runtime::SJsonWriter::SJsonWriter() noexcept
    : m_pBuffer(static_cast<char*>(std::malloc(runtime::JSON_DEF_BUFFER_LEN)))
    , m_nBufferSize(m_pBuffer ? JSON_DEF_BUFFER_LEN : 0)
    , m_nCurrentPos(0)
{
    if (!m_pBuffer)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to allocate initial JSON writer buffer");
    }
}

runtime::SJsonReader::SJsonReader(char* buffer, const std::size_t nSize) noexcept
    : m_pBuffer(buffer)
    , m_nBufferSize(nSize)
    , m_nCurrentPos(0)
    , m_bHalfPackage(false)
{
}

std::int32_t runtime::JsonWriterWriteEndToken(SJsonWriter* pJsonWriter) noexcept
{
    if (pJsonWriter->m_nCurrentPos > 0 && *(pJsonWriter->m_pBuffer + pJsonWriter->m_nCurrentPos - 1) == ',')
    {
        --pJsonWriter->m_nCurrentPos;
    }

    return JsonWriteBuffer('}', pJsonWriter);
}

std::int32_t runtime::JsonWriterWriteName(const char* pszLocalName, const std::size_t nLocalNameLen, SJsonWriter* pJsonWriter) noexcept
{
    if (JsonWriteBuffer('"', pJsonWriter) != 0)
    {
        return -1;
    }
    if (JsonWriteBuffer(pszLocalName, nLocalNameLen, pJsonWriter) != 0)
    {
        return -1;
    }
    if (JsonWriteBuffer('"', pJsonWriter) != 0)
    {
        return -1;
    }
    if (JsonWriteBuffer(':', pJsonWriter) != 0)
    {
        return -1;
    }
    return 0;
}

// clang-format off
/**
 * @brief Read a character from the JSON reader buffer
 * @param pJsonReader Pointer to the JSON reader
 * @param advance Whether to advance the position after reading
 * @return The character read, or -1 if end of buffer reached
 */
std::int32_t runtime::JsonReadChar(SJsonReader* pJsonReader, const bool advance) noexcept
{
    std::int32_t c;

    if (pJsonReader->m_nCurrentPos < pJsonReader->m_nBufferSize) RUNTIME_CORE_LIKELY_ATTR
        {
            c = static_cast<unsigned char>(*(pJsonReader->m_pBuffer + pJsonReader->m_nCurrentPos));
            if (advance)
            {
                ++pJsonReader->m_nCurrentPos;
            }
        }
    else RUNTIME_CORE_UNLIKELY_ATTR
        {
            c = -1;
            pJsonReader->m_bHalfPackage = true;
        }

    return c;
}
// clang-format on

std::int32_t runtime::JsonWriterWriteString(const char* pszValue, const std::size_t nValueLen, SJsonWriter* pJsonWriter) noexcept
{
    if (JsonWriteBuffer('"', pJsonWriter) != 0)
    {
        return -1;
    }

    const char* pCurrent = pszValue;
    const char* pEnd = pszValue + nValueLen;
    const char* pLastWrite = pCurrent;
    const char* pEscapeSequence;

    while (pCurrent < pEnd)
    {
        unsigned char uch = static_cast<unsigned char>(*pCurrent);
        switch (*pCurrent)
        {
            case '"':
                pEscapeSequence = "\\\"";
                break;
            case '\\':
                pEscapeSequence = "\\\\";
                break;
            case '\b':
                pEscapeSequence = "\\b";
                break;
            case '\f':
                pEscapeSequence = "\\f";
                break;
            case '\n':
                pEscapeSequence = "\\n";
                break;
            case '\r':
                pEscapeSequence = "\\r";
                break;
            case '\t':
                pEscapeSequence = "\\t";
                break;
            default:
                pEscapeSequence = nullptr;
                break;
        }

        if (!pEscapeSequence && uch < 0x20)
        {
            if (pCurrent > pLastWrite)
            {
                if (JsonWriteBuffer(pLastWrite, static_cast<std::size_t>(pCurrent - pLastWrite), pJsonWriter) != 0)
                {
                    return -1;
                }
            }
            char uni[6] = {'\\', 'u', '0', '0', 0, 0};
            static const char hex[] = "0123456789ABCDEF";
            uni[4] = hex[(uch >> 4) & 0x0F];
            uni[5] = hex[uch & 0x0F];
            if (JsonWriteBuffer(uni, 6, pJsonWriter) != 0)
            {
                return -1;
            }
            pLastWrite = pCurrent + 1;
        }
        else if (pEscapeSequence)
        {
            if (pCurrent > pLastWrite)
            {
                if (JsonWriteBuffer(pLastWrite, static_cast<std::size_t>(pCurrent - pLastWrite), pJsonWriter) != 0)
                {
                    return -1;
                }
            }
            if (JsonWriteBuffer(pEscapeSequence, 2, pJsonWriter) != 0)
            {
                return -1;
            }
            pLastWrite = pCurrent + 1;
        }

        ++pCurrent;
    }

    // Append the remaining characters (if any)
    if (pCurrent > pLastWrite)
    {
        if (JsonWriteBuffer(pLastWrite, static_cast<std::size_t>(pCurrent - pLastWrite), pJsonWriter) != 0)
        {
            return -1;
        }
    }

    return JsonWriteBuffer('"', pJsonWriter);
}

std::int32_t runtime::JsonWriterWriteBoolean(const bool rValue, SJsonWriter* pJsonWriter) noexcept
{
    if (rValue)
    {
        return JsonWriteBuffer("true", 4, pJsonWriter);
    }
    else
    {
        return JsonWriteBuffer("false", 5, pJsonWriter);
    }
}

std::int32_t runtime::EnLargeJsonWriter(SJsonWriter* pJsonWriter, const std::size_t nNewSize) noexcept
{
    // Skip reallocation when the existing writer buffer is already large enough.
    if (nNewSize <= pJsonWriter->m_nBufferSize)
    {
        return 0;
    }
    const auto pTempBuffer = static_cast<char*>(std::malloc(nNewSize));
    if (RUNTIME_CORE_LIKELY(pTempBuffer))
    {
        ::memcpy(pTempBuffer, pJsonWriter->m_pBuffer, pJsonWriter->m_nBufferSize);
        std::free(pJsonWriter->m_pBuffer);
        pJsonWriter->m_pBuffer = pTempBuffer;
        pJsonWriter->m_nBufferSize = nNewSize;
        return 0;
    }
    else
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to allocate JSON writer buffer, size={}", nNewSize);
        return -1;
    }
}

std::int32_t runtime::JsonWriteBuffer(const char* buff, const std::size_t buff_len, SJsonWriter* pJsonWriter) noexcept
{
    // prevent size_t overflow when computing need
    if (RUNTIME_CORE_UNLIKELY(buff_len > static_cast<std::size_t>(-1) - pJsonWriter->m_nCurrentPos))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("JsonWriteBuffer size overflow");
        return -1;
    }
    if (RUNTIME_CORE_UNLIKELY((pJsonWriter->m_nBufferSize - pJsonWriter->m_nCurrentPos) < buff_len))
    {
        const std::size_t need = pJsonWriter->m_nCurrentPos + buff_len;
        std::size_t grow = pJsonWriter->m_nBufferSize + (pJsonWriter->m_nBufferSize >> 1) + 64;
        if (grow < need)
            grow = need;
        if (RUNTIME_CORE_UNLIKELY(grow < pJsonWriter->m_nBufferSize))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("JsonWriteBuffer grow wrap");
            return -1;
        }
        if (EnLargeJsonWriter(pJsonWriter, grow) != 0)
        {
            return -1;
        }
    }

    ::memcpy(pJsonWriter->m_pBuffer + pJsonWriter->m_nCurrentPos, buff, buff_len);
    pJsonWriter->m_nCurrentPos += buff_len;
    return 0;
}

std::int32_t runtime::JsonWriteBuffer(const char c, SJsonWriter* pJsonWriter) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(pJsonWriter->m_nBufferSize <= pJsonWriter->m_nCurrentPos))
    {
        const std::size_t need = pJsonWriter->m_nCurrentPos + 1;
        std::size_t grow = pJsonWriter->m_nBufferSize ? (pJsonWriter->m_nBufferSize + (pJsonWriter->m_nBufferSize >> 1) + 64) : need;
        if (grow < need)
            grow = need;
        if (RUNTIME_CORE_UNLIKELY(grow < pJsonWriter->m_nBufferSize))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("JsonWriteBuffer grow wrap");
            return -1;
        }
        if (EnLargeJsonWriter(pJsonWriter, grow) != 0)
        {
            return -1;
        }
    }

    *(pJsonWriter->m_pBuffer + pJsonWriter->m_nCurrentPos) = c;
    pJsonWriter->m_nCurrentPos += 1;
    return 0;
}

std::int32_t runtime::JsonReaderNextToken(SJsonReader* pJsonReader) noexcept
{
    char c;

    // Iterate through the buffer starting from the current position until a non-space character is found
    while (pJsonReader->m_nCurrentPos < pJsonReader->m_nBufferSize)
    {
        // Get the current character and increment the position
        c = pJsonReader->m_pBuffer[pJsonReader->m_nCurrentPos++];

        // Check if the character is not a space (skip whitespace characters)
        if (JsonIsNotSpace(c))
        {
            // Return the token type for the current character
            return JsonGetTokenType(c);
        }
    }

    // Buffer ended: mark half package and return error
    pJsonReader->m_bHalfPackage = true;
    return EN_TOKEN_ERR;
}

std::int32_t runtime::JsonAdvanceAndReadNextToken(SJsonReader* pJsonReader) noexcept
{
    std::int32_t c = EN_TOKEN_ERR;

    // Iterate through the buffer starting from the current position, skipping spaces
    while (pJsonReader->m_nCurrentPos < pJsonReader->m_nBufferSize)
    {
        c = static_cast<unsigned char>(pJsonReader->m_pBuffer[pJsonReader->m_nCurrentPos]);

        // If the character is not a space, break the loop
        if (JsonIsSpace(c))
        {
            // Move to the next character
            ++pJsonReader->m_nCurrentPos;
        }
        else
        {
            break;
        }
    }

    if (pJsonReader->m_nCurrentPos >= pJsonReader->m_nBufferSize)
    {
        pJsonReader->m_bHalfPackage = true;
        return EN_TOKEN_ERR;
    }

    // Return the token type for the current character
    return JsonGetTokenType(c);
}

std::int32_t runtime::JsonReaderGetName(SJsonBuf& buffer, SJsonReader* pJsonReader) noexcept
{
    // Get the next token to check for the potential key name
    std::int32_t nRes = JsonReaderNextToken(pJsonReader);

    // If the next token is a 'next element' token, skip it
    if (EN_TOKEN_NEXT_ELEMENT == nRes)
    {
        nRes = JsonReaderNextToken(pJsonReader);
    }

    // If the token is a valid string, process it as the key name
    if (RUNTIME_CORE_LIKELY(EN_TOKEN_STRING == nRes))
    {
        const std::size_t nStart = pJsonReader->m_nCurrentPos; // Starting position of the string
        // Read until unescaped '"'
        for (;;)
        {
            std::int32_t c = JsonReadChar(pJsonReader, true);
            if (c == -1)
            {
                return -1;
            }
            if (c == '"')
            {
                break;
            }
            if (c == '\\')
            {
                // Skip escaped character if any
                c = JsonReadChar(pJsonReader, true);
                if (c == -1)
                {
                    return -1;
                }
            }
        }

        buffer.m_pBuf = pJsonReader->m_pBuffer + nStart;
        buffer.m_nLen = pJsonReader->m_nCurrentPos - nStart - 1; // exclude closing quote
        return 0;                                                // Successfully found the string
    }

    // Return an error if the token is not a valid string
    return -1;
}

std::int32_t runtime::JsonReaderGetString(SJsonBuf& buffer, SJsonReader* pJsonReader) noexcept
{
    // Ensure the next token is a valid string
    if (EN_TOKEN_STRING != JsonReaderNextToken(pJsonReader))
    {
        return -1; // Return error if not a valid string token
    }

    // Set the starting position for reading the string
    const std::size_t nStart = pJsonReader->m_nCurrentPos;
    char* pRead = pJsonReader->m_pBuffer + nStart;
    char* pWrite = pRead;
    bool transFlag = false; // processing escape sequence

    for (;;)
    {
        if (pJsonReader->m_nCurrentPos >= pJsonReader->m_nBufferSize)
        {
            pJsonReader->m_bHalfPackage = true;
            return -1;
        }
        const std::int32_t c = static_cast<unsigned char>(*pRead++);
        pJsonReader->m_nCurrentPos++;

        if (transFlag)
        {
            transFlag = false;
            switch (c)
            {
                case 'b':
                    *pWrite++ = 0x08;
                    break;
                case 'f':
                    *pWrite++ = 0x0c;
                    break;
                case 'n':
                    *pWrite++ = 0x0a;
                    break;
                case 'r':
                    *pWrite++ = 0x0d;
                    break;
                case 't':
                    *pWrite++ = 0x09;
                    break;
                case '"':
                    *pWrite++ = '"';
                    break;
                case '\\':
                    *pWrite++ = '\\';
                    break;
                case '/':
                    *pWrite++ = '/';
                    break;
                case 'u':
                {
                    // Decode minimal \uXXXX (only BMP). Writer emits \u00XX for control chars
                    if (pJsonReader->m_nCurrentPos + 4 > pJsonReader->m_nBufferSize)
                    {
                        pJsonReader->m_bHalfPackage = true;
                        return -1;
                    }
                    auto hexval = [](char ch) noexcept -> int
                    {
                        if (ch >= '0' && ch <= '9')
                        {
                            return ch - '0';
                        }
                        if (ch >= 'a' && ch <= 'f')
                        {
                            return 10 + (ch - 'a');
                        }
                        if (ch >= 'A' && ch <= 'F')
                        {
                            return 10 + (ch - 'A');
                        }
                        return -1;
                    };
                    // Read 4 hex digits, but don't advance pRead yet - that's done by the main loop
                    int h1 = hexval(pRead[0]);
                    int h2 = hexval(pRead[1]);
                    int h3 = hexval(pRead[2]);
                    int h4 = hexval(pRead[3]);
                    if (h1 < 0 || h2 < 0 || h3 < 0 || h4 < 0)
                    {
                        // Invalid sequence: keep literal
                        *pWrite++ = '\\';
                        *pWrite++ = 'u';
                        break;
                    }
                    // Consume the 4 hex digits (main loop already consumed the 'u')
                    pRead += 4;
                    pJsonReader->m_nCurrentPos += 4;

                    unsigned int code = (static_cast<unsigned int>(h1) << 12) | (static_cast<unsigned int>(h2) << 8) |
                        (static_cast<unsigned int>(h3) << 4) | static_cast<unsigned int>(h4);
                    if (code <= 0xFFU)
                    {
                        *pWrite++ = static_cast<char>(code);
                    }
                    else
                    {
                        // Non-ASCII: preserve minimally as UTF-8 encoding
                        if (code <= 0x07FFU)
                        {
                            *pWrite++ = static_cast<char>(0xC0 | ((code >> 6) & 0x1F));
                            *pWrite++ = static_cast<char>(0x80 | (code & 0x3F));
                        }
                        else
                        {
                            *pWrite++ = static_cast<char>(0xE0 | ((code >> 12) & 0x0F));
                            *pWrite++ = static_cast<char>(0x80 | ((code >> 6) & 0x3F));
                            *pWrite++ = static_cast<char>(0x80 | (code & 0x3F));
                        }
                    }
                    break;
                }
                default:
                    // Unknown escape, keep as-is
                    *pWrite++ = '\\';
                    *pWrite++ = static_cast<char>(c);
                    break;
            }
        }
        else
        {
            if (c == '"') // End of string
            {
                break;
            }
            if (c == '\\')
            {
                transFlag = true;
                continue;
            }
            *pWrite++ = static_cast<char>(c);
        }
    }

    buffer.m_pBuf = pJsonReader->m_pBuffer + nStart;
    buffer.m_nLen = static_cast<std::size_t>(pWrite - (pJsonReader->m_pBuffer + nStart));
    return 0;
}

std::int32_t runtime::JsonReaderGetNumber(SJsonBuf& buffer, SJsonReader* pJsonReader) noexcept
{
    if (RUNTIME_CORE_LIKELY(EN_TOKEN_NUMBER == JsonAdvanceAndReadNextToken(pJsonReader)))
    {
        buffer.m_pBuf = pJsonReader->m_pBuffer + pJsonReader->m_nCurrentPos;
        buffer.m_nLen = getJsonNumberLength(buffer.m_pBuf, pJsonReader->m_nBufferSize - pJsonReader->m_nCurrentPos);
        pJsonReader->m_nCurrentPos += buffer.m_nLen;

        return 0;
    }

    return -1;
}

std::int32_t runtime::JsonReaderGetBoolean(bool& rValue, SJsonReader* pJsonReader) noexcept
{
    // Advance and get the next token (boolean)
    const std::int32_t nRes = JsonAdvanceAndReadNextToken(pJsonReader);
    if (RUNTIME_CORE_UNLIKELY(EN_TOKEN_BOOLEAN != nRes))
    {
        return -1; // Return error if the token is not a boolean
    }

    const char* p = pJsonReader->m_pBuffer + pJsonReader->m_nCurrentPos;
    const std::size_t remainingBufferSize = pJsonReader->m_nBufferSize - pJsonReader->m_nCurrentPos;
    auto isDelimiter = [](char ch) noexcept
    { return JsonIsSpace(ch) || ch == ',' || ch == ']' || ch == '}'; };

    if (remainingBufferSize < 4)
    {
        pJsonReader->m_bHalfPackage = true;
        return -1;
    }
    if (remainingBufferSize >= 4 && ::memcmp(p, "true", 4) == 0)
    {
        const char next = (pJsonReader->m_nCurrentPos + 4 < pJsonReader->m_nBufferSize) ? p[4] : '\0';
        if (next == '\0' || isDelimiter(next))
        {
            rValue = true;
            pJsonReader->m_nCurrentPos += 4;
            return 0;
        }
    }
    if (remainingBufferSize < 5)
    {
        pJsonReader->m_bHalfPackage = true;
        return -1;
    }
    if (remainingBufferSize >= 5 && ::memcmp(p, "false", 5) == 0)
    {
        const char next = (pJsonReader->m_nCurrentPos + 5 < pJsonReader->m_nBufferSize) ? p[5] : '\0';
        if (next == '\0' || isDelimiter(next))
        {
            rValue = false;
            pJsonReader->m_nCurrentPos += 5;
            return 0;
        }
    }
    return -1;
}

std::int32_t runtime::JsonReaderGetNull(SJsonReader* pJsonReader) noexcept
{
    // Advance to the next token and ensure it's a NULL token
    const std::int32_t nRes = JsonAdvanceAndReadNextToken(pJsonReader);
    if (RUNTIME_CORE_UNLIKELY(EN_TOKEN_NULL != nRes))
    {
        return -1; // Return -1 if it's not a "null" token
    }

    if (pJsonReader->m_nBufferSize - pJsonReader->m_nCurrentPos < 4)
    {
        pJsonReader->m_bHalfPackage = true;
        return -1;
    }

    const char* p = pJsonReader->m_pBuffer + pJsonReader->m_nCurrentPos;
    auto isDelimiter = [](char ch) noexcept
    { return JsonIsSpace(ch) || ch == ',' || ch == ']' || ch == '}'; };

    if (RUNTIME_CORE_LIKELY(::memcmp(p, "null", 4) == 0))
    {
        const char next = (pJsonReader->m_nCurrentPos + 4 < pJsonReader->m_nBufferSize) ? p[4] : '\0';
        if (next == '\0' || isDelimiter(next))
        {
            pJsonReader->m_nCurrentPos += 4;
            return 0;
        }
    }
    return -1;
}

std::int32_t runtime::JsonGetTokenType(const std::int32_t c) noexcept
{
    switch (c)
    {
        case '{':
            return EN_TOKEN_OBJECT_BEGIN;
        case '}':
            return EN_TOKEN_OBJECT_END;
        case ',':
            return EN_TOKEN_NEXT_ELEMENT;
        case ':':
            return EN_TOKEN_MEMBER_ASSIGN;
        case '"':
            return EN_TOKEN_STRING;
        case '-':
        case '0':
        case '1':
        case '2':
        case '3':
        case '4':
        case '5':
        case '6':
        case '7':
        case '8':
        case '9':
            return EN_TOKEN_NUMBER; // Further validation will be done elsewhere for complete number parsing
        case 't':
        case 'f':
            return EN_TOKEN_BOOLEAN;
        case 'n':
            return EN_TOKEN_NULL;
        case '[':
            return EN_TOKEN_ARRAY_BEGIN;
        case ']':
            return EN_TOKEN_ARRAY_END;
        case -1:
            return EN_TOKEN_ERR;
        default:
            return EN_TOKEN_OTHER;
    }
}
