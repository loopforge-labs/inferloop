#pragma once

#include "runtime_core/socket/socket_common.h"
#include "runtime_core/comm_def.h"


/**
 * @file http_types.h
 * @brief Core HTTP buffer types and socket I/O wrappers used by the HTTP protocol layer.
 *
 * Provides HttpBuffer (non-owning view) and HttpBlob (owned buffer) which replace
 * the SDP-specific CSdpBuffer and CSdpBlob in the ported HTTP stack.
 * Also provides ReadMsg/SendMsg socket helpers mapped from the SOS:: abstraction.
 */

#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <sys/socket.h>

#include "runtime_core/export.h"
#include "runtime_core/os/os_def.h"
#include "runtime_core/socket/socket_view.h"

namespace runtime
{
    // -------------------------------------------------------------------------
    // HttpBuffer — non-owning buffer view  (replaces SDP::CSdpBuffer)
    // -------------------------------------------------------------------------
    struct HttpBuffer
    {
        char*       m_pBuffer{nullptr};
        std::size_t m_nBufferLen{0};
    };

    // -------------------------------------------------------------------------
    // HttpBlob — owned binary buffer  (replaces SDP::CSdpBlob)
    // -------------------------------------------------------------------------
    class RUNTIME_CORE_EXPORT HttpBlob
    {
    public:
        HttpBlob() noexcept = default;

        HttpBlob(const HttpBlob&) = delete;
        HttpBlob& operator=(const HttpBlob&) = delete;

        HttpBlob(HttpBlob&& other) noexcept
            : m_pBuffer(other.m_pBuffer), m_nSize(other.m_nSize)
        {
            other.m_pBuffer = nullptr;
            other.m_nSize   = 0;
        }

        ~HttpBlob() noexcept { FreeBuffer(); }

        [[nodiscard]] char*       GetBuffer()  const noexcept { return m_pBuffer; }
        [[nodiscard]] std::size_t GetSize()    const noexcept { return m_nSize;   }

        void SetBuffer(char* p)          noexcept { m_pBuffer = p; }
        void SetSize(std::size_t sz)     noexcept { m_nSize   = sz; }

        void FreeBuffer() noexcept
        {
            if (m_pBuffer) { std::free(m_pBuffer); m_pBuffer = nullptr; }
            m_nSize = 0;
        }

        [[nodiscard]] bool IsEmpty() const noexcept { return m_pBuffer == nullptr || m_nSize == 0; }

    private:
        char*       m_pBuffer{nullptr};
        std::size_t m_nSize{0};
    };

    // -------------------------------------------------------------------------
    // Socket I/O helpers  (replaces SOS::ReadMsg / SOS::SendMsg)
    // These preserve the (buf, len, handle) argument order used in the SDP HTTP stack.
    // -------------------------------------------------------------------------
    namespace http
    {
        inline runtime::socket::s_size_t ReadMsg(void* buf, std::size_t len,
                                                  runtime::socket::handle_type handle) noexcept
        {
            return ::recv(handle, buf, len, 0);
        }

        inline runtime::socket::s_size_t SendMsg(const void* buf, std::size_t len,
                                                  runtime::socket::handle_type handle) noexcept
        {
            return ::send(handle, buf, len, MSG_NOSIGNAL);
        }
    } // namespace http
} // namespace runtime

// Helper macro used by http_common.cpp (replaces SDP_ADD_STRING)
#ifndef RUNTIME_CORE_ADD_STRING
#define RUNTIME_CORE_ADD_STRING(BUF, STR)              \
    std::memcpy(BUF, STR, RUNTIME_CORE_STR_LEN(STR));  \
    BUF += RUNTIME_CORE_STR_LEN(STR)
#endif

namespace runtime::socket
{
    // RAII wrapper for a socket handle (replaces runtime::socket::UniqueSocket)
    class UniqueSocket
    {
    public:
        UniqueSocket() noexcept = default;
        explicit UniqueSocket(handle_type h) noexcept : m_handle(h) {}
        UniqueSocket(const UniqueSocket&) = delete;
        UniqueSocket& operator=(const UniqueSocket&) = delete;
        UniqueSocket(UniqueSocket&& o) noexcept : m_handle(o.m_handle) { o.m_handle = RUNTIME_CORE_INVALID_HANDLE; }
        ~UniqueSocket() noexcept { if (m_handle != RUNTIME_CORE_INVALID_HANDLE) CloseSocket(m_handle); }

        [[nodiscard]] handle_type Get() const noexcept { return m_handle; }
        [[nodiscard]] bool IsValid() const noexcept { return m_handle != RUNTIME_CORE_INVALID_HANDLE; }
        handle_type Release() noexcept { auto h = m_handle; m_handle = RUNTIME_CORE_INVALID_HANDLE; return h; }
        void Reset() noexcept { if (m_handle != RUNTIME_CORE_INVALID_HANDLE) { CloseSocket(m_handle); m_handle = RUNTIME_CORE_INVALID_HANDLE; } }

    private:
        handle_type m_handle{RUNTIME_CORE_INVALID_HANDLE};
    };
} // namespace runtime::socket
