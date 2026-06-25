// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstdint>

#include "runtime_core/export.h"
#include "runtime_core/message_encoding/serialization_codec.h"

#include "runtime_core/protocol/http/i_url_proc.h"
#include "runtime_core/protocol/http/http_common_def.h"


#include "runtime_core/os/os_def.h"
#include "runtime_core/socket/socket_view.h"

namespace runtime
{
    class CHttpReqMethod
    {
    public:
        CHttpReqMethod() noexcept
        {
        }

        CHttpReqMethod(const RuntimeString& rStrMethodName, const RuntimeString& rStrURL, const RuntimeString& rStrVersion) noexcept
            : m_strMethodName(rStrMethodName)
            , m_strURL(rStrURL)
            , m_strVersion(rStrVersion)
        {
        }

        CHttpReqMethod(const char* pszMethodName, const char* pszURL, const char* pszVersion) noexcept
            : m_strMethodName(pszMethodName)
            , m_strURL(pszURL)
            , m_strVersion(pszVersion)
        {
        }

        // Non-const version for modification
        RuntimeString& GetMethodNameRef() noexcept
        {
            return m_strMethodName;
        }

        // Const version for read-only access
        const RuntimeString& GetMethodNameRef() const noexcept
        {
            return m_strMethodName;
        }

        RUNTIME_CORE_EXPORT void SetMethodName(EN_HTTP_METHOD nHttpMethod) noexcept;

        void SetMethodName(const HttpBuffer& rStrMethodName) noexcept
        {
            m_strMethodName.Assign(rStrMethodName.m_pBuffer, rStrMethodName.m_nBufferLen);
        }

        void SetMethodName(const char* pszMethodName, const std::size_t nMethodNameLen) noexcept
        {
            m_strMethodName.Assign(pszMethodName, nMethodNameLen);
        }

        // Non-const version for modification
        RuntimeString& GetURLRef() noexcept
        {
            return m_strURL;
        }

        // Const version for read-only access
        const RuntimeString& GetURLRef() const noexcept
        {
            return m_strURL;
        }

        void SetURL(const RuntimeString& rStrURL) noexcept
        {
            m_strURL = rStrURL;
        }

        void SetURL(const HttpBuffer& rStrURL) noexcept
        {
            m_strURL.Assign(rStrURL.m_pBuffer, rStrURL.m_nBufferLen);
        }

        void SetURL(const char* pszURL) noexcept
        {
            m_strURL = pszURL;
        }

        void SetURL(const char* pszURL, const std::size_t nLen) noexcept
        {
            m_strURL.Assign(pszURL, nLen);
        }

        RuntimeString& GetVersionRef() noexcept
        {
            return m_strVersion;
        }

        void SetVersion(const RuntimeString& rStrVersion) noexcept
        {
            m_strVersion = rStrVersion;
        }

        void SetVersion(const HttpBuffer& rStrVersion) noexcept
        {
            m_strVersion.Assign(rStrVersion.m_pBuffer, rStrVersion.m_nBufferLen);
        }

        void SetVersion(const char* pszVersion) noexcept
        {
            m_strVersion = pszVersion;
        }

        void SetVersion(const char* pszVersion, const std::size_t nLen) noexcept
        {
            m_strVersion.Assign(pszVersion, nLen);
        }

        void Clear() noexcept
        {
            m_strMethodName.Clear();
            m_strVersion.Clear();
        }

    private:
        RuntimeString m_strMethodName;
        RuntimeString m_strURL;
        RuntimeString m_strVersion;
    };

    class CHttpRspMethod
    {
    public:
        CHttpRspMethod() noexcept = default;

        CHttpRspMethod(const RuntimeString& rStrVersion, const std::uint32_t nResultCode, const RuntimeString& rStrResultString) noexcept
            : m_strVersion(rStrVersion)
            , m_nResultCode(nResultCode)
            , m_strResultString(rStrResultString)
        {
        }

        CHttpRspMethod(const char* pszVersion, const std::uint32_t nResultCode, const char* pszResultString) noexcept
            : m_strVersion(pszVersion)
            , m_nResultCode(nResultCode)
            , m_strResultString(pszResultString)
        {
        }

        // Non-const version for modification
        RuntimeString& GetVersionRef() noexcept
        {
            return m_strVersion;
        }

        // Const version for read-only access
        const RuntimeString& GetVersionRef() const noexcept
        {
            return m_strVersion;
        }

        void SetVersion(const RuntimeString& rStrVersion) noexcept
        {
            m_strVersion = rStrVersion;
        }

        void SetVersion(const HttpBuffer& rStrVersion) noexcept
        {
            m_strVersion.Assign(rStrVersion.m_pBuffer, rStrVersion.m_nBufferLen);
        }

        void SetVersion(const char* pszVersion) noexcept
        {
            m_strVersion = pszVersion;
        }

        void SetVersion(const char* pszVersion, const std::size_t nLen) noexcept
        {
            m_strVersion.Assign(pszVersion, nLen);
        }

        std::uint32_t GetResultCode() const noexcept
        {
            return m_nResultCode;
        }

        void SetOnlyResultCode(const std::uint32_t resultCode) noexcept
        {
            m_nResultCode = resultCode;
        }

        RUNTIME_CORE_EXPORT void SetResultCode(std::uint32_t nResultCode) noexcept;

        void SetResultString(const char* pszResultString, const std::size_t nResultStringLen) noexcept
        {
            m_strResultString.Assign(pszResultString, nResultStringLen);
        }

        // Non-const version for modification
        RuntimeString& GetResultStringRef() noexcept
        {
            return m_strResultString;
        }

        // Const version for read-only access
        const RuntimeString& GetResultStringRef() const noexcept
        {
            return m_strResultString;
        }

        void Clear() noexcept
        {
            m_strVersion.Clear();
            m_nResultCode = 200;
            m_strResultString.Clear();
        }

    private:
        RuntimeString m_strVersion;
        std::uint32_t m_nResultCode = 200;
        RuntimeString m_strResultString;
    };

    class RUNTIME_CORE_EXPORT CHttpReq : public CHttpBase
    {
    public:
        ~CHttpReq() noexcept override;

        std::int32_t SdpGetSize() noexcept;
        std::size_t SdpEncode(char* pBuffer) noexcept;

        CHttpReqMethod& GetHttpReqMethodRef() noexcept
        {
            return m_HttpReqMethod;
        }

    protected:
        CHttpReqMethod m_HttpReqMethod;
    };

    class RUNTIME_CORE_EXPORT CClientHttpReq : public CHttpReq
    {
        enum
        {
            EN_DEFAULT_TIMEOUT_VALUE = 30,
            EN_DEFAULT_RECONNECT_NUM = 3
        };

    public:
        CClientHttpReq() noexcept;
        ~CClientHttpReq() noexcept override;

        void SetTimeoutValue(const std::int32_t nTimeoutValue) noexcept
        {
            m_nTimeoutValue = nTimeoutValue;
        }

        std::int32_t GetTimeoutValue() const noexcept
        {
            return m_nTimeoutValue;
        }

        void SetConnectTimeoutValue(const std::int32_t nConnectTimeoutValue) noexcept
        {
            m_nConnectTimeoutValue = nConnectTimeoutValue;
        }

        std::int32_t GetConnectTimeoutValue() const noexcept
        {
            return m_nConnectTimeoutValue;
        }

        void SetReconnectNum(const std::int32_t nReconnectNum) noexcept
        {
            m_nReconnectNum = nReconnectNum;
        }

        std::int32_t GetReconnectNum() const noexcept
        {
            return m_nReconnectNum;
        }

        void SetHttpVersion10() noexcept
        {
            m_bHttpVersion11 = false;
        }

        bool IsHttpVersion11() const noexcept
        {
            return m_bHttpVersion11;
        }

        void SetKeepAlive(const bool flag) noexcept
        {
            if (flag)
            {
                m_nKeepAlive = 1;
            }
            else
            {
                m_nKeepAlive = 0;
            }
        }

        bool IsKeepAlive() const noexcept;

        RuntimeString& GetUrl() noexcept
        {
            return GetHttpReqMethodRef().GetURLRef();
        }

        void SetURL(const RuntimeString& rStrURL) noexcept
        {
            GetHttpReqMethodRef().SetURL(rStrURL);
        }

        void SetURL(const char* pszURL) noexcept
        {
            GetHttpReqMethodRef().SetURL(pszURL);
        }

        void SetURL(const char* pszURL, const std::size_t nLen) noexcept
        {
            GetHttpReqMethodRef().SetURL(pszURL, nLen);
        }

        void SetVersion(const RuntimeString& rStrVersion) noexcept
        {
            GetHttpReqMethodRef().SetVersion(rStrVersion);
        }

        void SetVersion(const HttpBuffer& rStrVersion) noexcept
        {
            GetHttpReqMethodRef().SetVersion(rStrVersion);
        }

        void SetVersion(const char* pszVersion) noexcept
        {
            GetHttpReqMethodRef().SetVersion(pszVersion);
        }

        void SetVersion(const char* pszVersion, const std::size_t nLen) noexcept
        {
            GetHttpReqMethodRef().SetVersion(pszVersion, nLen);
        }

        void SetCharset(const RuntimeString& strCharset) noexcept
        {
            m_strCharset = strCharset;
        }

        RuntimeString& GetCharsetRef() noexcept
        {
            return m_strCharset;
        }

        IClientUrlProc* GetUrlProc() const noexcept
        {
            return m_pUrlProc;
        }

        void SetUrlProc(IClientUrlProc* pUrlProc) noexcept
        {
            m_pUrlProc = pUrlProc;
        }

        runtime::socket::handle_type GetHandle() const noexcept
        {
            return m_handle;
        }

        runtime::socket::SocketView GetSocketView() const noexcept
        {
            return runtime::socket::SocketView(m_handle);
        }

        void SetHandle(const runtime::socket::handle_type handle) noexcept
        {
            m_handle = handle;
        }

        void SetHandle(const runtime::socket::SocketView socket) noexcept
        {
            m_handle = socket.getHandle();
        }

    private:
        RuntimeString m_strCharset;
        IClientUrlProc* m_pUrlProc;
        runtime::socket::handle_type m_handle;
        std::int32_t m_nTimeoutValue;
        std::int32_t m_nConnectTimeoutValue;
        std::int32_t m_nKeepAlive;
        std::int32_t m_nReconnectNum;
        bool m_bHttpVersion11;
    };

    class CServerHttpReq final : public CHttpReq
    {
    public:
        ~CServerHttpReq() noexcept override;

        void Clear() noexcept
        {
            GetHttpReqMethodRef().Clear();
            GetKeyValue().Clear();

            GetBodyRef().SetBuffer(nullptr);
            GetBodyRef().SetSize(0);
        }
    };

    class RUNTIME_CORE_EXPORT CHttpRsp : public CHttpBase
    {
    public:
        ~CHttpRsp() noexcept override;

        std::int32_t SdpGetSize() noexcept;
        std::size_t SdpEncode(char* pBuffer, const size_t nLen) noexcept;

        CHttpRspMethod& GetHttpRspMethodRef() noexcept
        {
            return m_HttpRspMethod;
        }

    protected:
        CHttpRspMethod m_HttpRspMethod;
    };

    class CClientHttpRsp final : public CHttpRsp
    {
    public:
        void Clear() noexcept
        {
            m_HttpRspMethod.Clear();
            GetKeyValue().Clear();

            m_Body.SetBuffer(nullptr);
            m_Body.SetSize(0);
        }
    };

    class CNewHttpsReqMsg
    {
    public:
        static constexpr std::uint16_t MSG_TYPE = static_cast<std::uint16_t>(runtime::http_msg_types::EN_ACCEPT_NEW_HTTPS_REQUEST_MSG);

        void getSerializedSize(std::size_t& size) noexcept
        {
            std::uintptr_t sslPtr = reinterpret_cast<std::uintptr_t>(m_pSsl);
            runtime::getSerializedSize(size, sslPtr);
            runtime::getSerializedSize(size, m_handle);
            runtime::getSerializedSize(size, m_nPortNo);
        }

        template <typename ENCODER_TYPE>
        void encodeValue(char*& buf) noexcept
        {
            std::uintptr_t sslPtr = reinterpret_cast<std::uintptr_t>(m_pSsl);
            runtime::encodeValue<ENCODER_TYPE>(buf, sslPtr);
            runtime::encodeValue<ENCODER_TYPE>(buf, m_handle);
            runtime::encodeValue<ENCODER_TYPE>(buf, m_nPortNo);
        }

        template <typename DECODER_TYPE>
        std::int32_t decodeValue(runtime::DecodeContext& cxt) noexcept
        {
            std::uintptr_t sslPtr{0};
            if (runtime::decodeValue<DECODER_TYPE>(sslPtr, cxt) != 0 ||
                runtime::decodeValue<DECODER_TYPE>(m_handle, cxt) != 0 ||
                runtime::decodeValue<DECODER_TYPE>(m_nPortNo, cxt) != 0)
            {
                return -1;
            }
            m_pSsl = reinterpret_cast<void*>(sslPtr);
            return 0;
        }

        template <typename DECODER_TYPE>
        std::int32_t destroyValue(runtime::DecodeContext& cxt) noexcept
        {
            std::uintptr_t sslPtr{0};
            return (runtime::destroyValue<DECODER_TYPE>(sslPtr, cxt) == 0
                    && runtime::destroyValue<DECODER_TYPE>(m_handle, cxt) == 0
                    && runtime::destroyValue<DECODER_TYPE>(m_nPortNo, cxt) == 0) ? 0 : -1;
        }

        void* m_pSsl{nullptr};
        runtime::socket::handle_type m_handle{RUNTIME_CORE_INVALID_HANDLE};
        std::uint16_t m_nPortNo{0};
    };

    /**
     * @brief Message carrying a newly-accepted HTTP request socket to the dispatcher.
     */
    class CAcceptNewHttpRequestMsg
    {
    public:
        static constexpr std::uint16_t MSG_TYPE =
            static_cast<std::uint16_t>(runtime::http_msg_types::EN_ACCEPT_NEW_HTTP_REQUEST_MSG);

        void AdoptSocket(runtime::socket::UniqueSocket&& sock) noexcept
        {
            m_handle = sock.Release();
        }

        runtime::socket::handle_type ReleaseHandle() noexcept
        {
            auto h = m_handle;
            m_handle = RUNTIME_CORE_INVALID_HANDLE;
            return h;
        }

        void getSerializedSize(std::size_t& size) noexcept
        {
            runtime::getSerializedSize(size, m_handle);
            runtime::getSerializedSize(size, m_nPortNo);
        }

        template <typename ENCODER_TYPE>
        void encodeValue(char*& buf) noexcept
        {
            runtime::encodeValue<ENCODER_TYPE>(buf, m_handle);
            runtime::encodeValue<ENCODER_TYPE>(buf, m_nPortNo);
        }

        template <typename DECODER_TYPE>
        std::int32_t decodeValue(runtime::DecodeContext& cxt) noexcept
        {
            return (runtime::decodeValue<DECODER_TYPE>(m_handle, cxt) == 0
                    && runtime::decodeValue<DECODER_TYPE>(m_nPortNo, cxt) == 0) ? 0 : -1;
        }

        template <typename DECODER_TYPE>
        std::int32_t destroyValue(runtime::DecodeContext& cxt) noexcept
        {
            return (runtime::destroyValue<DECODER_TYPE>(m_handle, cxt) == 0
                    && runtime::destroyValue<DECODER_TYPE>(m_nPortNo, cxt) == 0) ? 0 : -1;
        }

        runtime::socket::handle_type m_handle{RUNTIME_CORE_INVALID_HANDLE};
        std::uint16_t m_nPortNo{0};
    };

    std::int32_t ParseLine(HttpBuffer& rKey, HttpBuffer& rValue, char*& pBuf) noexcept;

    char* FindCRLFLWS(char* pBuffer) noexcept;
    char* FindCRLF(char* pBuffer) noexcept;

    template <typename STRING_PARA>
    void AddString(char*& pBuffer, const STRING_PARA& str) noexcept;

    void AddChar(char*& pBuffer, char c) noexcept;

    template <typename T>
    void AddNumber(char*& pBuffer, const size_t nLen, T num) noexcept;
} // namespace runtime
#include "runtime_core/protocol/http/http_common.inl"