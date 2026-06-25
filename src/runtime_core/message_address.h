// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/export.h"



namespace runtime
{
    /**
     * @class MessageAddress
     * @brief Compact 32-bit message routing address for distributed systems
     *
     * Encodes node and service information in a single 32-bit integer for
     * efficient message routing. Uses bit packing to minimize network overhead
     * and improve cache locality.
     *
     * **Memory Layout** (32 bits total):
     * ```
     * Bits 31-25 (7 bits): Node Type    (0-127)
     * Bits 24-16 (9 bits): Node ID      (0-511)
     * Bits 15-9  (7 bits): Service Type (0-127)
     * Bits 8-0   (9 bits): Service ID   (0-511)
     * ```
     *
     * **Design Rationale**:
     * - Total size: 4 bytes (vs. 8 bytes for unpacked fields + padding)
     * - Supports up to 128 node types, 512 nodes per type
     * - Supports up to 128 service types, 512 services per type
     * - Single-integer comparison for equality checks
     * - Cache-friendly (single 32-bit word)
     * - Efficient network serialization (4 bytes on wire)
     *
     * **Thread Safety**:
     * - Read operations (getters) are thread-safe
     * - Write operations (setters) require external synchronization
     * - Comparison operators are thread-safe
     *
     * @note All bit field operations use compile-time constants from
     *       BitFields::MsgAddr namespace for maintainability
     * @see BitFields::MsgAddr for bit field definitions
     */
    class RUNTIME_CORE_EXPORT MessageAddress
    {
    public:
        static constexpr std::int32_t K_MSG_HEAD_SIZE = sizeof(std::uint32_t);

        /**
         * @brief Default constructor - initializes with current process node info
         * @note Node type/ID obtained from AppManager::getNodeType/getNodeID()
         * @note Service type/ID are initialized to 0
         */
        MessageAddress() noexcept;

        MessageAddress(const MessageAddress& addr) = default;

        /**
         * @brief Construct address with explicit node and service information
         * @param nodeType Node type (0-127)
         * @param nodeID Node ID (0-511)
         * @param serviceType Service type (0-127)
         * @param serviceID Service ID (0-511)
         */
        MessageAddress(std::uint16_t nodeType, std::uint16_t nodeID, std::uint16_t serviceType, std::uint16_t serviceID) noexcept;

        /**
         * @brief Construct address with current node, explicit service
         * @param serviceType Service type (0-127)
         * @param serviceID Service ID (0-511)
         * @note Node type/ID obtained from AppManager (current process identity)
         */
        MessageAddress(std::uint16_t serviceType, std::uint16_t serviceID) noexcept;

        MessageAddress& operator=(const MessageAddress& addr) noexcept = default;
        bool operator==(const MessageAddress& addr) const noexcept;
        bool operator!=(const MessageAddress& addr) const noexcept;
        bool operator<(const MessageAddress& addr) const noexcept;

        /**
         * @brief Calculate encoded size (accumulator pattern)
         * @param[in,out] size Accumulated size, incremented by this address's size
         * @note This is an accumulator for batch encoding size calculation
         */
        void getEncodeSize(std::size_t& size) const noexcept;

        /**
         * @brief Encode address to network byte order
         * @param[in,out] code Pointer advanced by encoded size
         */
        void encode(char*& code) const noexcept;
        void decode(char*& code) noexcept;

        [[nodiscard]] std::uint16_t getNodeType() const noexcept;
        [[nodiscard]] std::uint16_t getNodeID() const noexcept;
        [[nodiscard]] std::uint16_t getServiceType() const noexcept;
        [[nodiscard]] std::uint16_t getServiceID() const noexcept;

        void setNodeType(std::uint16_t nodeType) noexcept;
        void setNodeID(std::uint16_t nodeID) noexcept;
        void setServiceType(std::uint16_t serviceType) noexcept;
        void setServiceID(std::uint16_t serviceID) noexcept;

        [[nodiscard]] std::string ToString() const noexcept;

    private:
        std::uint32_t m_addr;
    };
} // namespace runtime
#include "runtime_core/message_address.inl"
