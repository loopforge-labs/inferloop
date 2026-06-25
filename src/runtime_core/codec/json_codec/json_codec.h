// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "runtime_core/export.h"
#include "runtime_core/comm_def.h"
#include "runtime_core/container/runtime_string.h"
#include "runtime_core/container/runtime_string_view.h"
#include "runtime_core/codec/json_codec/json_api.h"

#define JSON_CODEC_FORWARD_CALL(FunctionCall)            \
    if (runtime::K_JSON_DECODE_RESULT_ERROR == FunctionCall) \
    {                                                    \
        return runtime::K_JSON_DECODE_RESULT_ERROR;      \
    }

namespace runtime
{
    enum : std::int32_t
    {
        K_JSON_DECODE_RESULT_ERROR = -1,
        K_JSON_DECODE_RESULT_OK = 0,
        K_JSON_DECODE_RESULT_EMPTY = 100,
        K_JSON_DECODE_RESULT_LOCAL_NAME_NOT_EQUAL = 101,
    };

    // -------------------------------------------------------------------------
    // Encode: T → SJsonWriter* (caller owns, must call JsonWriterFree)
    // -------------------------------------------------------------------------
    template <typename T>
    [[nodiscard("Must call JsonWriterFree() to avoid memory leak")]]
    SJsonWriter* JsonEncode(T& rCode, const char* pszLocalName, std::size_t nLocalNameLen) noexcept;

    template <typename T>
    [[nodiscard("Must call JsonWriterFree() to avoid memory leak")]]
    SJsonWriter* JsonEncode(T& rCode) noexcept;

    template <typename T>
    [[nodiscard("Must call JsonWriterFree() to avoid memory leak")]]
    SJsonWriter* JsonEncodeEx(T& rCode) noexcept;

    template <typename T>
    std::int32_t JsonEncode(std::string& str, T& rCode) noexcept;

    // -------------------------------------------------------------------------
    // Decode: SJsonReader* → T
    // -------------------------------------------------------------------------
    template <typename T>
    inline std::int32_t JsonDecode(T& rCode, SJsonReader* pJsonReader) noexcept;

    template <typename T>
    std::int32_t JsonDecode(T& rCode, char* buffer, std::size_t Size) noexcept;

    template <typename T>
    inline std::int32_t JsonDecode(T& rCode, std::string& str) noexcept;

    // -------------------------------------------------------------------------
    // Skip helpers
    // -------------------------------------------------------------------------
    RUNTIME_CORE_EXPORT std::int32_t SkipNode(SJsonReader* pJsonReader) noexcept;
    std::int32_t SkipObject(SJsonReader* pJsonReader) noexcept;
    std::int32_t SkipArray(SJsonReader* pJsonReader) noexcept;

    // -------------------------------------------------------------------------
    // IsStringEqual — used by macros in json_codec_bind_macros.h
    // -------------------------------------------------------------------------
    inline bool IsStringEqual(const char* a, std::size_t alen,
                               const char* b, std::size_t blen) noexcept
    {
        return alen == blen && (alen == 0 || std::memcmp(a, b, alen) == 0);
    }

    // =========================================================================
    // JsonBindAttr — init overloads (set default value for a field)
    // =========================================================================
    template <typename T>
    inline std::int32_t JsonBindAttr(T& rAttr) noexcept;

    template <typename T>
    inline std::int32_t JsonBindAttr(std::optional<T>& rAttr) noexcept;

    template <typename T>
    inline std::int32_t JsonBindAttr(std::vector<T>& rAttr) noexcept;

    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(RuntimeString& rAttr) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(RuntimeStringView& rAttr) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::string& rAttr) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::int8_t& rAttr) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::int16_t& rAttr) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::int32_t& rAttr) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::int64_t& rAttr) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::uint8_t& rAttr) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::uint16_t& rAttr) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::uint32_t& rAttr) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::uint64_t& rAttr) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(float& rAttr) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(double& rAttr) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(bool& rAttr) noexcept;

    // =========================================================================
    // JsonBindAttr — write overloads (T → SJsonWriter)
    // =========================================================================
    template <typename T>
    inline std::int32_t JsonBindAttr(T& rAttr, const char* pszLocalName,
                                      std::size_t nLocalNameLen, SJsonWriter* pJsonWriter) noexcept;

    template <typename T>
    inline std::int32_t JsonBindAttr(T& rAttr, SJsonWriter* pJsonWriter) noexcept;

    template <typename T>
    inline std::int32_t JsonBindAttr(std::optional<T>& rAttr, const char* pszLocalName,
                                      std::size_t nLocalNameLen, SJsonWriter* pJsonWriter) noexcept;

    template <typename T>
    inline std::int32_t JsonBindAttr(std::vector<T>& rAttr, SJsonWriter* pJsonWriter) noexcept;

    template <typename T, template <typename...> typename LIST>
    std::int32_t ListJsonBindAttr(LIST<T>& lst, SJsonWriter* pJsonWriter) noexcept;

    template <typename T>
    inline std::int32_t JsonBindAttrImpi(T& rAttr, SJsonWriter* pJsonWriter) noexcept;

    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(RuntimeString& rAttr, SJsonWriter* pJsonWriter) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(RuntimeStringView& rAttr, SJsonWriter* pJsonWriter) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::string& rAttr, SJsonWriter* pJsonWriter) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::int8_t rAttr, SJsonWriter* pJsonWriter) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::int16_t rAttr, SJsonWriter* pJsonWriter) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::int32_t rAttr, SJsonWriter* pJsonWriter) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::int64_t rAttr, SJsonWriter* pJsonWriter) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::uint8_t rAttr, SJsonWriter* pJsonWriter) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::uint16_t rAttr, SJsonWriter* pJsonWriter) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::uint32_t rAttr, SJsonWriter* pJsonWriter) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::uint64_t rAttr, SJsonWriter* pJsonWriter) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(float rAttr, SJsonWriter* pJsonWriter) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(double rAttr, SJsonWriter* pJsonWriter) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(bool rAttr, SJsonWriter* pJsonWriter) noexcept;

    // =========================================================================
    // JsonBindAttr — read overloads (SJsonReader → T)
    // =========================================================================
    template <typename T>
    std::int32_t JsonBindAttrOptCommon(T& rAttr, const char* pszLocalName,
                                        const std::size_t nLocalNameLen,
                                        SJsonReader* pJsonReader) noexcept;

    template <typename T>
    std::int32_t JsonBindAttr(std::optional<T>& rAttr, const char* pszLocalName,
                               std::size_t nLocalNameLen, SJsonReader* pJsonReader) noexcept;

    template <typename T>
    std::int32_t JsonBindAttr(T& rAttr, const char* pszLocalName,
                               std::size_t nLocalNameLen, SJsonReader* pJsonReader) noexcept;

    template <typename T>
    std::int32_t JsonBindAttr(T& rAttr, SJsonReader* pJsonReader) noexcept;

    template <typename T>
    inline std::int32_t JsonBindAttr(std::vector<T>& rAttr, SJsonReader* pJsonReader) noexcept;

    template <typename T, template <typename...> typename LIST>
    std::int32_t ListJsonBindAttr(LIST<T>& rAttr, SJsonReader* pJsonReader) noexcept;

    template <typename T>
    std::int32_t NumberBindAttrImpi(T& rAttr, SJsonReader* pJsonReader) noexcept;

    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(RuntimeString& rAttr, SJsonReader* pJsonReader) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(RuntimeStringView& rAttr, SJsonReader* pJsonReader) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::string& rAttr, SJsonReader* pJsonReader) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::int8_t& rAttr, SJsonReader* pJsonReader) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::int16_t& rAttr, SJsonReader* pJsonReader) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::int32_t& rAttr, SJsonReader* pJsonReader) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::int64_t& rAttr, SJsonReader* pJsonReader) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::uint8_t& rAttr, SJsonReader* pJsonReader) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::uint16_t& rAttr, SJsonReader* pJsonReader) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::uint32_t& rAttr, SJsonReader* pJsonReader) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(std::uint64_t& rAttr, SJsonReader* pJsonReader) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(float& rAttr, SJsonReader* pJsonReader) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(double& rAttr, SJsonReader* pJsonReader) noexcept;
    RUNTIME_CORE_EXPORT std::int32_t JsonBindAttr(bool& rAttr, SJsonReader* pJsonReader) noexcept;

    // -------------------------------------------------------------------------
    // CheckParamExist — used by JSON_BIND_ATTR macros
    // -------------------------------------------------------------------------
    template <typename T>
    std::int32_t CheckParamExist(T& rAttr, bool nFlag) noexcept;

    template <typename T>
    inline std::int32_t CheckParamExist(std::optional<T>& rAttr, bool nFlag) noexcept;

} // namespace runtime

#include "runtime_core/codec/json_codec/json_codec.inl"
