// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

// File: src/runtime_core/message_bit_fields.h
#pragma once

namespace runtime
{
    namespace BitFields
    {
        /**
         * @brief Bit fields for destination service address (16-bit)
         *
         * Layout:
         * Bits 15-9 (7 bits): Service Type (max value: 127)
         * Bits 8-0  (9 bits): Service ID   (max value: 511)
         */
        namespace DesSvcAddr
        {
            // Service Type (bits 15-9)
            constexpr std::uint16_t SERVICE_TYPE_BITS = 7;
            constexpr std::uint16_t SERVICE_TYPE_SHIFT = 9;
            constexpr std::uint16_t SERVICE_TYPE_MASK = 0x7F;         // 0b01111111
            constexpr std::uint16_t SERVICE_TYPE_CLEAR_MASK = 0x01FF; // 0b0000000111111111

            // Service ID (bits 8-0)
            constexpr std::uint16_t SERVICE_ID_BITS = 9;
            constexpr std::uint16_t SERVICE_ID_SHIFT = 0;
            constexpr std::uint16_t SERVICE_ID_MASK = 0x01FF;       // 0b0000000111111111
            constexpr std::uint16_t SERVICE_ID_CLEAR_MASK = 0xFE00; // 0b1111111000000000
        } // namespace DesSvcAddr

        /**
         * @brief Bit fields for MessageAddress (32-bit)
         *
         * Layout:
         * Bits 31-25 (7 bits): Node Type    (max value: 127)
         * Bits 24-16 (9 bits): Node ID      (max value: 511)
         * Bits 15-9  (7 bits): Service Type (max value: 127)
         * Bits 8-0   (9 bits): Service ID   (max value: 511)
         */
        namespace MsgAddr
        {
            // Node Type (bits 31-25)
            constexpr std::uint32_t NODE_TYPE_BITS = 7;
            constexpr std::uint32_t NODE_TYPE_SHIFT = 25;
            constexpr std::uint32_t NODE_TYPE_MASK = 0x7F;             // 0b01111111
            constexpr std::uint32_t NODE_TYPE_CLEAR_MASK = 0x01FFFFFF; // 0b00000001111111111111111111111111

            // Node ID (bits 24-16)
            constexpr std::uint32_t NODE_ID_BITS = 9;
            constexpr std::uint32_t NODE_ID_SHIFT = 16;
            constexpr std::uint32_t NODE_ID_MASK = 0x01FF;            // 0b0000000111111111
            constexpr std::uint32_t NODE_ID_CLEAR_MASK = 0xFE00FFFF; // 0b11111110000000001111111111111111

            // Service Type (bits 15-9)
            constexpr std::uint32_t SERVICE_TYPE_BITS = 7;
            constexpr std::uint32_t SERVICE_TYPE_SHIFT = 9;
            constexpr std::uint32_t SERVICE_TYPE_MASK = 0x7F;             // 0b01111111
            constexpr std::uint32_t SERVICE_TYPE_CLEAR_MASK = 0xFFFF01FF; // 0b11111111111111110000000111111111

            // Service ID (bits 8-0)
            constexpr std::uint32_t SERVICE_ID_BITS = 9;
            constexpr std::uint32_t SERVICE_ID_SHIFT = 0;
            constexpr std::uint32_t SERVICE_ID_MASK = 0x01FF;            // 0b0000000111111111
            constexpr std::uint32_t SERVICE_ID_CLEAR_MASK = 0xFFFFFE00; // 0b11111111111111111111111000000000
        } // namespace MsgAddr
    } // namespace BitFields
} // namespace runtime
