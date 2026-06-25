// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>

#include <gtest/gtest.h>

#include "runtime_core/app_manager.h"
#include "runtime_core/message_address.h"

namespace
{
    class NodeInfoGuard
    {
    public:
        NodeInfoGuard(std::uint16_t nodeType, std::uint16_t nodeID) noexcept
            : oldNodeType_(runtime::AppManager::getNodeType())
            , oldNodeID_(runtime::AppManager::getNodeID())
        {
            runtime::AppManager::setNodeType(nodeType);
            runtime::AppManager::setNodeID(nodeID);
        }

        ~NodeInfoGuard() noexcept
        {
            runtime::AppManager::setNodeType(oldNodeType_);
            runtime::AppManager::setNodeID(oldNodeID_);
        }

    private:
        std::uint16_t oldNodeType_;
        std::uint16_t oldNodeID_;
    };
}

TEST(MessageAddressTest, TypeContractsAndCoreApisAreNoexcept)
{
    using runtime::MessageAddress;

    static_assert(std::is_nothrow_copy_constructible_v<MessageAddress>);
    static_assert(std::is_nothrow_copy_assignable_v<MessageAddress>);
    static_assert(noexcept(MessageAddress()));
    static_assert(noexcept(MessageAddress(1U, 2U, 3U, 4U)));
    static_assert(noexcept(MessageAddress(3U, 4U)));
    static_assert(noexcept(std::declval<const MessageAddress&>().getNodeType()));
    static_assert(noexcept(std::declval<const MessageAddress&>().getNodeID()));
    static_assert(noexcept(std::declval<const MessageAddress&>().getServiceType()));
    static_assert(noexcept(std::declval<const MessageAddress&>().getServiceID()));
    static_assert(noexcept(std::declval<MessageAddress&>().setNodeType(1U)));
    static_assert(noexcept(std::declval<MessageAddress&>().setNodeID(1U)));
    static_assert(noexcept(std::declval<MessageAddress&>().setServiceType(1U)));
    static_assert(noexcept(std::declval<MessageAddress&>().setServiceID(1U)));
    static_assert(noexcept(std::declval<const MessageAddress&>() == std::declval<const MessageAddress&>()));
    static_assert(noexcept(std::declval<const MessageAddress&>() != std::declval<const MessageAddress&>()));
    static_assert(noexcept(std::declval<const MessageAddress&>() < std::declval<const MessageAddress&>()));
    static_assert(noexcept(std::declval<const MessageAddress&>().getEncodeSize(std::declval<std::size_t&>())));
    static_assert(noexcept(std::declval<const MessageAddress&>().encode(std::declval<char*&>())));
    static_assert(noexcept(std::declval<MessageAddress&>().decode(std::declval<char*&>())));

    EXPECT_EQ(MessageAddress::K_MSG_HEAD_SIZE, static_cast<std::int32_t>(sizeof(std::uint32_t)));
}

TEST(MessageAddressTest, ExplicitConstructorAndSettersPreservePackedFields)
{
    runtime::MessageAddress addr(1U, 2U, 3U, 4U);

    EXPECT_EQ(addr.getNodeType(), 1U);
    EXPECT_EQ(addr.getNodeID(), 2U);
    EXPECT_EQ(addr.getServiceType(), 3U);
    EXPECT_EQ(addr.getServiceID(), 4U);

    addr.setNodeType(127U);
    addr.setNodeID(511U);
    addr.setServiceType(126U);
    addr.setServiceID(510U);

    EXPECT_EQ(addr.getNodeType(), 127U);
    EXPECT_EQ(addr.getNodeID(), 511U);
    EXPECT_EQ(addr.getServiceType(), 126U);
    EXPECT_EQ(addr.getServiceID(), 510U);
}

TEST(MessageAddressTest, CopyConstructionAndAssignmentProduceIndependentValueCopies)
{
    runtime::MessageAddress original(7U, 8U, 9U, 10U);
    runtime::MessageAddress copied(original);
    runtime::MessageAddress assigned(0U, 0U, 0U, 0U);
    assigned = original;

    EXPECT_EQ(copied, original);
    EXPECT_EQ(assigned, original);

    copied.setServiceID(11U);
    assigned.setNodeType(6U);

    EXPECT_EQ(original.getServiceID(), 10U);
    EXPECT_EQ(original.getNodeType(), 7U);
    EXPECT_NE(copied, original);
    EXPECT_NE(assigned, original);
}

TEST(MessageAddressTest, DefaultAndServiceConstructorsUseCurrentNodeInfo)
{
    NodeInfoGuard nodeGuard(12U, 34U);

    const runtime::MessageAddress defaultAddr;
    EXPECT_EQ(defaultAddr.getNodeType(), 12U);
    EXPECT_EQ(defaultAddr.getNodeID(), 34U);
    EXPECT_EQ(defaultAddr.getServiceType(), 0U);
    EXPECT_EQ(defaultAddr.getServiceID(), 0U);

    const runtime::MessageAddress serviceAddr(56U, 78U);
    EXPECT_EQ(serviceAddr.getNodeType(), 12U);
    EXPECT_EQ(serviceAddr.getNodeID(), 34U);
    EXPECT_EQ(serviceAddr.getServiceType(), 56U);
    EXPECT_EQ(serviceAddr.getServiceID(), 78U);
}

TEST(MessageAddressTest, ComparisonAndToStringReflectAddressContents)
{
    const runtime::MessageAddress lhs(1U, 2U, 3U, 4U);
    const runtime::MessageAddress same(1U, 2U, 3U, 4U);
    const runtime::MessageAddress greater(1U, 2U, 3U, 5U);

    EXPECT_TRUE(lhs == same);
    EXPECT_FALSE(lhs != same);
    EXPECT_TRUE(lhs != greater);
    EXPECT_TRUE(lhs < greater);
    EXPECT_EQ(lhs.ToString(), "NodeType:1, NodeID:2, ServiceType:3, ServiceID:4");
}

TEST(MessageAddressTest, EachSetterOnlyUpdatesItsOwnBitField)
{
    runtime::MessageAddress addr(7U, 8U, 9U, 10U);

    addr.setNodeType(11U);
    EXPECT_EQ(addr.getNodeType(), 11U);
    EXPECT_EQ(addr.getNodeID(), 8U);
    EXPECT_EQ(addr.getServiceType(), 9U);
    EXPECT_EQ(addr.getServiceID(), 10U);

    addr.setNodeID(12U);
    EXPECT_EQ(addr.getNodeType(), 11U);
    EXPECT_EQ(addr.getNodeID(), 12U);
    EXPECT_EQ(addr.getServiceType(), 9U);
    EXPECT_EQ(addr.getServiceID(), 10U);

    addr.setServiceType(13U);
    EXPECT_EQ(addr.getNodeType(), 11U);
    EXPECT_EQ(addr.getNodeID(), 12U);
    EXPECT_EQ(addr.getServiceType(), 13U);
    EXPECT_EQ(addr.getServiceID(), 10U);

    addr.setServiceID(14U);
    EXPECT_EQ(addr.getNodeType(), 11U);
    EXPECT_EQ(addr.getNodeID(), 12U);
    EXPECT_EQ(addr.getServiceType(), 13U);
    EXPECT_EQ(addr.getServiceID(), 14U);
}

TEST(MessageAddressTest, GetEncodeSizeAccumulatesAndEncodeDecodeRoundTrip)
{
    const runtime::MessageAddress original(127U, 511U, 63U, 255U);

    std::size_t encodedSize = 5U;
    original.getEncodeSize(encodedSize);
    EXPECT_EQ(encodedSize, 5U + sizeof(std::uint32_t));

    char buffer[sizeof(std::uint32_t)] = {};
    char* writePtr = buffer;
    original.encode(writePtr);
    EXPECT_EQ(writePtr - buffer, static_cast<std::ptrdiff_t>(sizeof(std::uint32_t)));

    runtime::MessageAddress decoded(0U, 0U, 0U, 0U);
    char* readPtr = buffer;
    decoded.decode(readPtr);
    EXPECT_EQ(readPtr - buffer, static_cast<std::ptrdiff_t>(sizeof(std::uint32_t)));
    EXPECT_EQ(decoded, original);
}

TEST(MessageAddressTest, SequentialDecodeConsumesBufferInOrder)
{
    const runtime::MessageAddress first(1U, 101U, 11U, 201U);
    const runtime::MessageAddress second(2U, 102U, 12U, 202U);

    char buffer[sizeof(std::uint32_t) * 2U] = {};
    char* writePtr = buffer;
    first.encode(writePtr);
    second.encode(writePtr);
    EXPECT_EQ(writePtr - buffer, static_cast<std::ptrdiff_t>(sizeof(buffer)));

    runtime::MessageAddress decodedFirst(0U, 0U, 0U, 0U);
    runtime::MessageAddress decodedSecond(0U, 0U, 0U, 0U);
    char* readPtr = buffer;
    decodedFirst.decode(readPtr);
    decodedSecond.decode(readPtr);
    EXPECT_EQ(readPtr - buffer, static_cast<std::ptrdiff_t>(sizeof(buffer)));
    EXPECT_EQ(decodedFirst, first);
    EXPECT_EQ(decodedSecond, second);
}
