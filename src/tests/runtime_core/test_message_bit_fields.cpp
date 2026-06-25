// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstdint>
#include <cstring>
#include <type_traits>

#include <gtest/gtest.h>

#include "runtime_core/message_address.h"
#include "runtime_core/message_bit_fields.h"

TEST(MessageBitFieldsTest, DesSvcAddrMasksPackAndUnpackIndependentFields)
{
    using namespace runtime::BitFields::DesSvcAddr;

    constexpr std::uint16_t serviceType = SERVICE_TYPE_MASK;
    constexpr std::uint16_t serviceId = SERVICE_ID_MASK;
    constexpr std::uint16_t packed =
        static_cast<std::uint16_t>((serviceType << SERVICE_TYPE_SHIFT) | (serviceId << SERVICE_ID_SHIFT));

    EXPECT_EQ(static_cast<std::uint16_t>((packed >> SERVICE_TYPE_SHIFT) & SERVICE_TYPE_MASK), serviceType);
    EXPECT_EQ(static_cast<std::uint16_t>((packed >> SERVICE_ID_SHIFT) & SERVICE_ID_MASK), serviceId);
    EXPECT_EQ(static_cast<std::uint16_t>(packed & SERVICE_TYPE_CLEAR_MASK), serviceId);
    EXPECT_EQ(
        static_cast<std::uint16_t>(packed & SERVICE_ID_CLEAR_MASK),
        static_cast<std::uint16_t>(serviceType << SERVICE_TYPE_SHIFT));
}

TEST(MessageBitFieldsTest, MsgAddrMasksPackAndUnpackAllCoordinates)
{
    using namespace runtime::BitFields::MsgAddr;

    constexpr std::uint32_t nodeType = NODE_TYPE_MASK;
    constexpr std::uint32_t nodeId = NODE_ID_MASK;
    constexpr std::uint32_t serviceType = SERVICE_TYPE_MASK;
    constexpr std::uint32_t serviceId = SERVICE_ID_MASK;
    constexpr std::uint32_t packed =
        (nodeType << NODE_TYPE_SHIFT)
        | (nodeId << NODE_ID_SHIFT)
        | (serviceType << SERVICE_TYPE_SHIFT)
        | (serviceId << SERVICE_ID_SHIFT);

    EXPECT_EQ((packed >> NODE_TYPE_SHIFT) & NODE_TYPE_MASK, nodeType);
    EXPECT_EQ((packed >> NODE_ID_SHIFT) & NODE_ID_MASK, nodeId);
    EXPECT_EQ((packed >> SERVICE_TYPE_SHIFT) & SERVICE_TYPE_MASK, serviceType);
    EXPECT_EQ((packed >> SERVICE_ID_SHIFT) & SERVICE_ID_MASK, serviceId);
}

TEST(MessageBitFieldsTest, ClearMasksOnlyResetTheirTargetField)
{
    using namespace runtime::BitFields::MsgAddr;

    constexpr std::uint32_t packed =
        (NODE_TYPE_MASK << NODE_TYPE_SHIFT)
        | (NODE_ID_MASK << NODE_ID_SHIFT)
        | (SERVICE_TYPE_MASK << SERVICE_TYPE_SHIFT)
        | (SERVICE_ID_MASK << SERVICE_ID_SHIFT);

    EXPECT_EQ(packed & NODE_TYPE_CLEAR_MASK, packed & 0x01FFFFFFU);
    EXPECT_EQ(packed & NODE_ID_CLEAR_MASK, packed & 0xFE00FFFFU);
    EXPECT_EQ(packed & SERVICE_TYPE_CLEAR_MASK, packed & 0xFFFF01FFU);
    EXPECT_EQ(packed & SERVICE_ID_CLEAR_MASK, packed & 0xFFFFFE00U);
}

TEST(MessageBitFieldsTest, BitLayoutConstantsRemainConsistentAndNonOverlapping)
{
    namespace Des = runtime::BitFields::DesSvcAddr;
    static_assert(Des::SERVICE_TYPE_BITS + Des::SERVICE_ID_BITS == 16U);
    static_assert((Des::SERVICE_TYPE_MASK << Des::SERVICE_TYPE_SHIFT) == Des::SERVICE_ID_CLEAR_MASK);
    static_assert(Des::SERVICE_TYPE_CLEAR_MASK == Des::SERVICE_ID_MASK);
    static_assert(((Des::SERVICE_TYPE_MASK << Des::SERVICE_TYPE_SHIFT) & Des::SERVICE_ID_MASK) == 0U);

    namespace Msg = runtime::BitFields::MsgAddr;
    static_assert(Msg::NODE_TYPE_BITS + Msg::NODE_ID_BITS + Msg::SERVICE_TYPE_BITS + Msg::SERVICE_ID_BITS == 32U);
    static_assert((Msg::NODE_TYPE_MASK << Msg::NODE_TYPE_SHIFT) == 0xFE000000U);
    static_assert((Msg::NODE_ID_MASK << Msg::NODE_ID_SHIFT) == 0x01FF0000U);
    static_assert((Msg::SERVICE_TYPE_MASK << Msg::SERVICE_TYPE_SHIFT) == 0x0000FE00U);
    static_assert((Msg::SERVICE_ID_MASK << Msg::SERVICE_ID_SHIFT) == 0x000001FFU);
    static_assert(((Msg::NODE_TYPE_MASK << Msg::NODE_TYPE_SHIFT) & (Msg::NODE_ID_MASK << Msg::NODE_ID_SHIFT)) == 0U);
    static_assert(((Msg::NODE_ID_MASK << Msg::NODE_ID_SHIFT) & (Msg::SERVICE_TYPE_MASK << Msg::SERVICE_TYPE_SHIFT)) == 0U);
    static_assert(((Msg::SERVICE_TYPE_MASK << Msg::SERVICE_TYPE_SHIFT) & (Msg::SERVICE_ID_MASK << Msg::SERVICE_ID_SHIFT)) == 0U);
}

TEST(MessageBitFieldsTest, ZeroValuedCoordinatesEncodeWithoutBleedingIntoOtherFields)
{
    using namespace runtime::BitFields::MsgAddr;

    constexpr std::uint32_t packedOnlyNodeId = (1U << NODE_ID_SHIFT);
    constexpr std::uint32_t packedOnlyServiceType = (1U << SERVICE_TYPE_SHIFT);

    EXPECT_EQ((packedOnlyNodeId >> NODE_TYPE_SHIFT) & NODE_TYPE_MASK, 0U);
    EXPECT_EQ((packedOnlyNodeId >> NODE_ID_SHIFT) & NODE_ID_MASK, 1U);
    EXPECT_EQ((packedOnlyNodeId >> SERVICE_TYPE_SHIFT) & SERVICE_TYPE_MASK, 0U);
    EXPECT_EQ((packedOnlyNodeId >> SERVICE_ID_SHIFT) & SERVICE_ID_MASK, 0U);

    EXPECT_EQ((packedOnlyServiceType >> NODE_TYPE_SHIFT) & NODE_TYPE_MASK, 0U);
    EXPECT_EQ((packedOnlyServiceType >> NODE_ID_SHIFT) & NODE_ID_MASK, 0U);
    EXPECT_EQ((packedOnlyServiceType >> SERVICE_TYPE_SHIFT) & SERVICE_TYPE_MASK, 1U);
    EXPECT_EQ((packedOnlyServiceType >> SERVICE_ID_SHIFT) & SERVICE_ID_MASK, 0U);
}

TEST(MessageBitFieldsTest, MsgAddrUsesExpectedFixedWidthUnsignedStorage)
{
    static_assert(std::is_same_v<decltype(runtime::BitFields::DesSvcAddr::SERVICE_TYPE_MASK), const std::uint16_t>);
    static_assert(std::is_same_v<decltype(runtime::BitFields::MsgAddr::NODE_TYPE_MASK), const std::uint32_t>);
    static_assert(runtime::MessageAddress::K_MSG_HEAD_SIZE == static_cast<std::int32_t>(sizeof(std::uint32_t)));
}
