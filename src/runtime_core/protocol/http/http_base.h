// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/protocol/http/http_types.h"
#include "runtime_core/export.h"
#include "runtime_core/comm_def.h"
#include "runtime_core/container/runtime_string.h"
#include <cstdint>
#include <cstddef>



namespace runtime
{
    class RUNTIME_CORE_EXPORT CHttpBase
    {
        static constexpr std::size_t STORE_CHUNKED_BUFFER_INFO_LEN = 18;

    public:
        CHttpBase() noexcept;
        virtual ~CHttpBase() noexcept;

        RuntimeString& GetKeyValue() noexcept;
        void PushKeyValue(const char* pszKey, std::size_t nKey, const char* pszValue, std::size_t nValue) noexcept;
        void PushKeyValue(const RuntimeString& rStrKey, const RuntimeString& rStrValue) noexcept;

        template <typename NUMBER_TYPE>
        void PushKeyValue(const char* pszKey, std::size_t nKey, NUMBER_TYPE nValue) noexcept;

        HttpBlob& GetBodyRef() noexcept;
        void SetChunked(bool bChunked) noexcept;
        bool IsChunked() const noexcept;

    protected:
        std::size_t BaseGetSize() noexcept;
        void BaseEncode(char*& pBuffer) const noexcept;

        RuntimeString m_sKeyValue;
        HttpBlob m_Body;
        bool m_bChunked;
    };
} // namespace runtime
#include "runtime_core/protocol/http/http_base.inl"