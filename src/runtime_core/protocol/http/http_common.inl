// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

template <typename STRING_PARA>
void runtime::AddString(char*& pBuffer, const STRING_PARA& str) noexcept
{
    if (!str.isEmpty())
    {
        std::memcpy(pBuffer, str.c_str(), str.Size());
        pBuffer += str.Size();
    }
}

inline void runtime::AddChar(char*& pBuffer, const char c) noexcept
{
    *pBuffer = c;
    ++pBuffer;
}

template <typename T>
inline void runtime::AddNumber(char*& pBuffer, const size_t nLen, T num) noexcept
{
    pBuffer += runtime::Itoa(pBuffer, nLen, num);
}