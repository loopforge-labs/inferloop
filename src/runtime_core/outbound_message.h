// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/export.h"

#include <type_traits>
#include <utility>

#include "runtime_core/log.h"
#include "runtime_core/message.h"

namespace runtime
{
    /**
     * @brief Send an runtime message to a destination service with source info
     *
     * @tparam T Message type. Must provide:
     *         - static constexpr std::int16_t MSG_TYPE
     *         - void getSerializedSize(std::size_t& outSize) noexcept
     *         - void encodeValue<Encoder>(char*& buffer) noexcept
     *
     * @param t Message object to send
     * @param rDesAddr Destination service address
     * @param srcType Source service type
     * @param srcID Source service ID
     * @return 0 on success, -1 on failure:
     *         - Message allocation failed (out of memory)
     *         - Target service/node unreachable (queue full, service stopped)
     *         - Encoding failed (malformed message structure)
     */
    template <typename T>
    [[nodiscard]] std::int32_t sendMessage(T& t, const MessageAddress& rDesAddr, std::uint16_t srcType, std::uint16_t srcID) noexcept;

    /**
     * @brief Send an runtime message to a destination service
     *
     * @tparam T Message type (see above for requirements)
     * @param t Message object to send
     * @param rDesAddr Destination service address
     * @return 0 on success, -1 on failure:
     *         - Message allocation failed (out of memory)
     *         - Target service/node unreachable (queue full, service stopped)
     *         - Encoding failed (malformed message structure)
     */
    template <typename T>
    [[nodiscard]] std::int32_t sendMessage(T& t, const MessageAddress& rDesAddr) noexcept;

    template <typename T>
    [[nodiscard]] inline std::int32_t sendMessage(T& t, std::uint16_t serviceType) noexcept;

    template <typename T>
    [[nodiscard]] inline std::int32_t sendMessage(T& t, std::uint16_t serviceType, std::uint16_t serviceID) noexcept;

    /**
     * @brief Send a raw runtime message pointer to a destination
     *
     * @param message Pointer to the message to send
     * @param rDesAddr Destination service address
     * @return 0 on success, -1 on failure:
     *         - Target service/node unreachable (queue full, service stopped)
     *
     * @note This is a low-level API. Prefer template-based sendMessage for type safety.
     * @note Routes locally if destination node matches current node, otherwise forwards to remote node.
     */
    [[nodiscard]] RUNTIME_CORE_EXPORT std::int32_t sendMessage(Message* message, const MessageAddress& rDesAddr) noexcept;

    [[nodiscard]] std::int32_t SendMsgToService(Message* message, std::uint16_t serviceType, std::uint16_t serviceID) noexcept;

    /**
     * @brief Allocate and encode an runtime message from a message object
     *
     * @tparam T Message type (see sendMessage for requirements)
     * @param t Message object to encode
     * @return Pointer to allocated Message, or nullptr on failure (out of memory)
     *
     * @warning Caller must free using deleteMessage
     * @note Typically used internally by sendMessage
     */
    template <typename T>
    [[nodiscard]] Message* prepareMessage(T& t) noexcept;

    namespace detail
    {
        template <typename T, typename = void>
        struct hasSyncMsgID : std::false_type
        {
        };

        template <typename T>
        struct hasSyncMsgID<T, std::void_t<decltype(std::declval<T&>().m_sysID)>> : std::true_type
        {
        };

        template <typename T>
        void setSyncMsgIDIfPresent(Message& message, const T& msg) noexcept;

        template <typename T>
        [[nodiscard]] std::int32_t sendMessageImpl(T& t, Message* message, const MessageAddress& rDesAddr) noexcept;
    }
} // namespace runtime
#include "runtime_core/outbound_message.inl"
