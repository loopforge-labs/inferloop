// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <list>

#include "runtime_core/comm_def.h"

#include "runtime_core/export.h"

#include "runtime_core/message_encoding/serialization_codec.h"
#include "runtime_core/os/os_def.h"

namespace runtime
{
    class StopServiceMessage
    {
    public:
        static constexpr std::uint16_t MSG_TYPE = static_cast<std::uint16_t>(runtime::MSG_TYPE::kServiceStop);

        void getSerializedSize(std::size_t& size) noexcept
        {
            runtime::getSerializedSize(size, m_sysID);
        }

        template <typename ENCODER_TYPE>
        void encodeValue(char*& buf) noexcept
        {
            runtime::encodeValue<ENCODER_TYPE>(buf, m_sysID);
        }

        template <typename DECODER_TYPE>
        std::int32_t decodeValue(runtime::DecodeContext& cxt) noexcept
        {
            return runtime::decodeValue<DECODER_TYPE>(m_sysID, cxt) ? -1 : 0;
        }

        template <typename DECODER_TYPE>
        std::int32_t destroyValue(runtime::DecodeContext& cxt) noexcept
        {
            return runtime::destroyValue<DECODER_TYPE>(m_sysID, cxt) ? -1 : 0;
        }

        std::uint32_t m_sysID = 0;
    };

    class ExitServiceMessage
    {
    public:
        static constexpr std::uint16_t MSG_TYPE = static_cast<std::uint16_t>(runtime::MSG_TYPE::kServiceExit);

        void getSerializedSize(std::size_t& size) noexcept
        {
            runtime::getSerializedSize(size, m_sysID);
        }

        template <typename ENCODER_TYPE>
        void encodeValue(char*& buf) noexcept
        {
            runtime::encodeValue<ENCODER_TYPE>(buf, m_sysID);
        }

        template <typename DECODER_TYPE>
        std::int32_t decodeValue(runtime::DecodeContext& cxt) noexcept
        {
            return runtime::decodeValue<DECODER_TYPE>(m_sysID, cxt) ? -1 : 0;
        }

        template <typename DECODER_TYPE>
        std::int32_t destroyValue(runtime::DecodeContext& cxt) noexcept
        {
            return runtime::destroyValue<DECODER_TYPE>(m_sysID, cxt) ? -1 : 0;
        }

        std::uint32_t m_sysID = 0;
    };

    class DispatchInfoChangedNotification
    {
    public:
        static constexpr std::uint16_t MSG_TYPE = static_cast<std::uint16_t>(runtime::MSG_TYPE::kDispatcherInfoChange);

        void getSerializedSize(std::size_t& size) noexcept
        {
            runtime::getSerializedSize(size, m_dummy);
        }

        template <typename ENCODER_TYPE>
        void encodeValue(char*& buf) noexcept
        {
            runtime::encodeValue<ENCODER_TYPE>(buf, m_dummy);
        }

        template <typename DECODER_TYPE>
        std::int32_t decodeValue(runtime::DecodeContext& cxt) noexcept
        {
            return runtime::decodeValue<DECODER_TYPE>(m_dummy, cxt) ? -1 : 0;
        }

        template <typename DECODER_TYPE>
        std::int32_t destroyValue(runtime::DecodeContext& cxt) noexcept
        {
            return runtime::destroyValue<DECODER_TYPE>(m_dummy, cxt) ? -1 : 0;
        }

        std::uint32_t m_dummy = 0;
    };

    class GarbageReclaimMessage
    {
    public:
        static constexpr std::uint16_t MSG_TYPE = static_cast<std::uint16_t>(runtime::MSG_TYPE::kGarbageReclaim);

        void getSerializedSize(std::size_t& size) noexcept
        {
            runtime::getSerializedSize(size, m_dummy);
        }

        template <typename ENCODER_TYPE>
        void encodeValue(char*& buf) noexcept
        {
            runtime::encodeValue<ENCODER_TYPE>(buf, m_dummy);
        }

        template <typename DECODER_TYPE>
        std::int32_t decodeValue(runtime::DecodeContext& cxt) noexcept
        {
            return runtime::decodeValue<DECODER_TYPE>(m_dummy, cxt) ? -1 : 0;
        }

        template <typename DECODER_TYPE>
        std::int32_t destroyValue(runtime::DecodeContext& cxt) noexcept
        {
            return runtime::destroyValue<DECODER_TYPE>(m_dummy, cxt) ? -1 : 0;
        }

        std::uint32_t m_dummy = 0;
    };

    class ForwardDispatchInfoChangeItem
    {
    public:
        void getSerializedSize(std::size_t& size) noexcept
        {
            runtime::getSerializedSize(size, m_taskType);
            runtime::getSerializedSize(size, m_msgTypeList);
        }

        template <typename ENCODER_TYPE>
        void encodeValue(char*& buf) noexcept
        {
            runtime::encodeValue<ENCODER_TYPE>(buf, m_taskType);
            runtime::encodeValue<ENCODER_TYPE>(buf, m_msgTypeList);
        }

        template <typename DECODER_TYPE>
        std::int32_t decodeValue(runtime::DecodeContext& cxt) noexcept
        {
            if (runtime::decodeValue<DECODER_TYPE>(m_taskType, cxt)) { return -1; }
            return runtime::decodeValue<DECODER_TYPE>(m_msgTypeList, cxt) ? -1 : 0;
        }

        template <typename DECODER_TYPE>
        std::int32_t destroyValue(runtime::DecodeContext& cxt) noexcept
        {
            if (runtime::destroyValue<DECODER_TYPE>(m_taskType, cxt)) { return -1; }
            return runtime::destroyValue<DECODER_TYPE>(m_msgTypeList, cxt) ? -1 : 0;
        }

        std::uint16_t m_taskType;
        std::list<std::uint16_t> m_msgTypeList;
    };

    class RUNTIME_CORE_EXPORT AcceptProtocolRequestMessage
    {
    public:
        static constexpr std::uint16_t MSG_TYPE = static_cast<std::uint16_t>(runtime::MSG_TYPE::kAcceptControlRequest);

        ~AcceptProtocolRequestMessage() noexcept;
        [[nodiscard]] runtime::socket::handle_type getHandle() const noexcept;
        [[nodiscard]] bool hasValidHandle() const noexcept;
        [[nodiscard]] runtime::socket::handle_type releaseHandle() noexcept;
        [[nodiscard]] runtime::socket::handle_type releaseSocket() noexcept;
        void adoptSocket(runtime::socket::handle_type handle) noexcept;

        void getSerializedSize(std::size_t& size) noexcept
        {
            runtime::getSerializedSize(size, m_handle);
            runtime::getSerializedSize(size, m_itemList);
        }

        template <typename ENCODER_TYPE>
        void encodeValue(char*& buf) noexcept
        {
            runtime::encodeValue<ENCODER_TYPE>(buf, m_handle);
            runtime::encodeValue<ENCODER_TYPE>(buf, m_itemList);
        }

        template <typename DECODER_TYPE>
        std::int32_t decodeValue(runtime::DecodeContext& cxt) noexcept
        {
            if (runtime::decodeValue<DECODER_TYPE>(m_handle, cxt)) { return -1; }
            return runtime::decodeValue<DECODER_TYPE>(m_itemList, cxt) ? -1 : 0;
        }

        template <typename DECODER_TYPE>
        std::int32_t destroyValue(runtime::DecodeContext& cxt) noexcept
        {
            if (runtime::destroyValue<DECODER_TYPE>(m_handle, cxt)) { return -1; }
            return runtime::destroyValue<DECODER_TYPE>(m_itemList, cxt) ? -1 : 0;
        }

        runtime::socket::handle_type m_handle = RUNTIME_CORE_INVALID_HANDLE;
        std::list<ForwardDispatchInfoChangeItem> m_itemList;
    };
} // namespace runtime
