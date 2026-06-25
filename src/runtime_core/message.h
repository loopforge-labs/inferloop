// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/export.h"

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#endif

#include "runtime_core/message_address.h"

namespace runtime
{
    /**
     * @class Message
     * @brief Core message data structure for runtime communication
     *
     * Message represents a network message with header and body sections.
     * The class uses a non-standard memory layout with the flexible array
     * member pattern to store message body contiguously with the header.
     *
     * Memory management:
     * - Create with newMessage(), never with new
     * - Delete with deleteMessage(), never with delete
     * - Clone with cloneMessage() as copy/move are disabled
     *
     * @note Not thread-safe: synchronization must be handled by caller
     * @note Memory layout is customized - standard allocation not supported
     */
    class RUNTIME_CORE_EXPORT Message
    {
    public:
        static constexpr std::int32_t K_MSG_HEAD_SIZE = sizeof(std::uint16_t) + sizeof(std::uint16_t) + sizeof(std::uint32_t) + MessageAddress::K_MSG_HEAD_SIZE;
        explicit Message(std::size_t msgBodyLen = 0) noexcept;
        Message(std::size_t msgBodyLen, std::uint16_t msgType) noexcept;

        Message(const Message& rMessage) = delete;
        Message& operator=(const Message& rMessage) = delete;
        Message(Message&& rMessage) = delete;
        Message& operator=(Message&& rMessage) = delete;

        /**
         * @brief Calculate total memory size needed for a message
         * @param msgBodyLen Desired message body length
         * @return Total size including header and body
         * @note For m_body[0]: sizeof(Message) excludes the zero-length array
         *       For m_body[1]: must subtract 1 when transitioning
         */
        static std::size_t calcMessageSize(std::size_t msgBodyLen) noexcept;

        [[nodiscard]] static char* getMsgPtr(char* msgBodyPtr) noexcept;
        [[nodiscard]] char* getMsgPtr() noexcept;
        [[nodiscard]] std::size_t getMsgLen() const noexcept;
        /**
         * @brief Get pointer to message body buffer
         * @return Pointer to the start of message body (not including header)
         */
        [[nodiscard]] char* getMsgBodyPtr() noexcept;

        /**
         * @brief Get the length of the message body
         * @return Length in bytes, excluding the message header
         */
        [[nodiscard]] std::uint32_t getMsgBodyLen() const noexcept;

        /**
         * @brief Set the message body length
         * @param msgBodyLen New body length in bytes
         * @warning Caller must ensure buffer is large enough
         */
        void setMsgBodyLen(std::uint32_t msgBodyLen) noexcept;

        /**
         * @brief Get message type identifier
         * @return Message type (application-defined)
         */
        [[nodiscard]] std::uint16_t getMsgType() const noexcept;

        /**
         * @brief Set message type identifier
         * @param messageType Message type (application-defined)
         */
        void setMsgType(std::uint16_t messageType) noexcept;

        [[nodiscard]] std::uint32_t getSyncMsgID() const noexcept;
        void setSyncMsgID(std::uint32_t sysID) noexcept;

        [[nodiscard]] std::uint16_t getSrcNodeType() const noexcept;
        void setSrcNodeType(std::uint16_t sourceNodeType) noexcept;

        [[nodiscard]] std::uint16_t getSrcNodeID() const noexcept;
        void setSrcNodeID(std::uint16_t sourceNodeID) noexcept;

        [[nodiscard]] std::uint16_t getSrcServiceType() const noexcept;
        void setSrcServiceType(std::uint16_t serviceType) noexcept;

        [[nodiscard]] std::uint16_t getSrcServiceID() const noexcept;
        void setSrcServiceID(std::uint16_t serviceID) noexcept;

        /**
         * @brief Get destination service type (7-bit field)
         * @return Service type identifier (0-127)
         * @note Extracted from bits 15-9 of m_desSvcAddr
         */
        [[nodiscard]] std::uint16_t getDesServiceType() const noexcept;

        /**
         * @brief Set destination service type (7-bit field)
         * @param serviceType Service type identifier (0-127)
         * @warning Values > 127 will trigger assertion in Debug builds
         * @note Modifies bits 15-9 of m_desSvcAddr
         */
        void setDesServiceType(std::uint16_t serviceType) noexcept;

        /**
         * @brief Get destination service ID (9-bit field)
         * @return Service ID (0-511)
         * @note Extracted from bits 8-0 of m_desSvcAddr
         */
        [[nodiscard]] std::uint16_t getDesServiceID() const noexcept;

        /**
         * @brief Set destination service ID (9-bit field)
         * @param serviceID Service ID (0-511)
         * @warning Values > 511 will trigger assertion in Debug builds
         * @note Modifies bits 8-0 of m_desSvcAddr
         */
        void setDesServiceID(std::uint16_t serviceID) noexcept;

        [[nodiscard]] MessageAddress& getSrcMsgAddr() noexcept;
        [[nodiscard]] const MessageAddress& getSrcMsgAddr() const noexcept;
        void setSrcMsgAddr(const MessageAddress& rSrcMsgAddr) noexcept;

        void Encode() noexcept;
        void Decode(char* code) noexcept;


        std::uint16_t m_msgType;
        std::uint16_t m_desSvcAddr;
        std::uint32_t m_msgBodyLen;
        std::uint32_t m_syncMsgID;
        MessageAddress m_srcMsgAddr;
#ifdef TARGET_32BIT
        std::size_t m_padding; // Padding for 32-bit alignment (unused, for binary compatibility)
#endif

    public:
        /**
         * @brief Intrusive linked list pointer (not owned by this message)
         *
         * Used for message queue management. The container (e.g., message queue)
         * owns the messages and is responsible for cleanup.
         *
         * @warning Do not manually delete messages pointed to by m_next
         */
        Message* m_next;

        /**
         * @brief Back-pointer to the owning service (not owned by this message)
         *
         * Points to the IService instance that created or is processing this message.
         * Used for routing and callback purposes.
         *
         * @warning Do not cast or delete this pointer unless you know the exact type
         * @note Lifetime: Must outlive this message
         */
        void* m_service;

    private:
        char m_body[0]; // Not standard C++, potential portability issues
    };

    // Compile-time assertion: ensure message header fits within single cache line (64 bytes)
    // for optimal memory access performance on modern CPUs
    static_assert(sizeof(Message) <= 64, "Message header exceeds cache line size (64 bytes)");

    /**
     * @brief Clone an existing runtime message
     * @param message Source message to clone (can be nullptr)
     * @return Newly allocated message copy, or nullptr if allocation failed
     * @note Caller must call deleteMessage() to free the returned message
     */
    [[nodiscard]] RUNTIME_CORE_EXPORT Message* cloneMessage(Message* message) noexcept;

    /**
     * @brief Create a new runtime message with default type
     * @param size Message body size in bytes
     * @return Newly allocated message, or nullptr if allocation failed
     * @note Caller must call deleteMessage() to free the returned message
     */
    [[nodiscard]] inline Message* newMessage(std::size_t size) noexcept;

    /**
     * @brief Create a new runtime message with specified type
     * @param size Message body size in bytes
     * @param msgType Message type identifier
     * @return Newly allocated message, or nullptr if allocation failed
     * @note Caller must call deleteMessage() to free the returned message
     */
    [[nodiscard]] RUNTIME_CORE_EXPORT Message* newMessage(std::size_t size, const std::uint16_t msgType) noexcept;

    /**
     * @brief Delete an runtime message created by newMessage/cloneMessage
     * @param message Message to delete (can be nullptr)
     * @warning Do NOT use standard delete operator - use this function only
     */
    RUNTIME_CORE_EXPORT void deleteMessage(Message* message) noexcept;
} // namespace runtime

#include "runtime_core/message.inl"

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif