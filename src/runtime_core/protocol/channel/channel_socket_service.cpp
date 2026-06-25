// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include "runtime_core/project_assert.h"

#include "runtime_core/log.h"
#include "runtime_core/protocol/channel/channel_socket_service.h"

#include "runtime_core/os/os_last_error.h"

runtime::ChannelSocketService::~ChannelSocketService() noexcept = default;

runtime::ChannelSocketService::ChannelSocketService() noexcept
: m_msgBuffer(nullptr), m_msgBufferLen(0)
{
}

char* runtime::ChannelSocketService::EnsureBufferSize(std::size_t size) noexcept
{
    if (RUNTIME_CORE_LIKELY(m_msgBufferLen >= size))
    {
        return m_msgBuffer;
    }

    if (m_msgBuffer)
    {
        RUNTIME_CORE_SIZE_FREE(m_msgBuffer, m_msgBufferLen);
        m_msgBuffer = nullptr;
        m_msgBufferLen = 0;
    }

    char* newBuf = static_cast<char*>(RUNTIME_CORE_SIZE_MALLOC(size));
    if (RUNTIME_CORE_UNLIKELY(!newBuf))
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Failed to allocate message buffer (size={})", size);
        return nullptr;
    }

    m_msgBuffer = newBuf;
    m_msgBufferLen = static_cast<std::uint32_t>(size);
    
    return m_msgBuffer;
}

std::int32_t runtime::ChannelSocketService::OnInit() noexcept
{
    m_msgBuffer = static_cast<char*>(RUNTIME_CORE_SIZE_MALLOC(kInitMsgBufLen));
    if (RUNTIME_CORE_UNLIKELY(!m_msgBuffer))
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Failed to allocate message buffer (size={})", kInitMsgBufLen);
        m_msgBufferLen = 0;

        return -1;
    }
    else
    {
        m_msgBufferLen = kInitMsgBufLen;
    }

    return ServiceReactor::OnInit();
}

std::int32_t runtime::ChannelSocketService::OnExit() noexcept
{
    if (m_msgBuffer)
    {
        RUNTIME_CORE_ASSERT(m_msgBufferLen > 0);
        RUNTIME_CORE_SIZE_FREE(m_msgBuffer, m_msgBufferLen);
        m_msgBuffer = nullptr;
        m_msgBufferLen = 0;
    }

    return ServiceReactor::OnExit();
}
