// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <string>

#include <gtest/gtest.h>

#include "runtime_core/log.h"
#include "runtime_core/message_encoding/serialization_codec.h"
#include "runtime_core/runtime_log.h"

TEST(RuntimeLogStateTest, InitializationMarkersToggleGlobalReadyFlag)
{
    runtime::MarkLogUninitialized();
    EXPECT_FALSE(runtime::isLogInitialized());
    EXPECT_TRUE(runtime::isWriteLog(runtime::kRunLogType, runtime::kLevelError));
    EXPECT_TRUE(runtime::isWriteRunLogFine());
    EXPECT_TRUE(runtime::isWriteRunLogInfo());
    EXPECT_TRUE(runtime::isWriteRunLogWarning());
    EXPECT_TRUE(runtime::isWriteRunLogError());

    runtime::MarkLogInitialized();
    EXPECT_TRUE(runtime::isLogInitialized());

    runtime::MarkLogUninitialized();
    EXPECT_FALSE(runtime::isLogInitialized());
}

TEST(RuntimeLogStateTest, ChangeLogLevelIsSafeWhenLogSystemIsNotReady)
{
    runtime::MarkLogUninitialized();
    runtime::ChangeLogLevel(runtime::kLevelFine, runtime::kRunLogType);
    SUCCEED();
}

TEST(RuntimeLogMessageTest, LogMessageRoundTripsThroughCodec)
{
    runtime::RuntimeLog::LogMessage msg;
    msg.m_log.Assign("hello runtime log", 17U);
    msg.m_writeFileName.Assign("runtime_log_test.cpp", 20U);
    msg.m_writeFileLine = 1234U;
    msg.m_logType = runtime::kInterfaceLogType;
    msg.m_logSup = 1U;

    char* buffer = nullptr;
    std::size_t bufferLen = 0;
    ASSERT_EQ(runtime::encodeMessage(msg, buffer, bufferLen), 0);
    ASSERT_NE(buffer, nullptr);

    runtime::RuntimeLog::LogMessage decoded;
    ASSERT_EQ(runtime::decodeStrictMessage(decoded, buffer, bufferLen), 0);
    EXPECT_EQ(std::string(decoded.m_log.data(), decoded.m_log.Size()), "hello runtime log");
    EXPECT_EQ(std::string(decoded.m_writeFileName.data(), decoded.m_writeFileName.Size()), "runtime_log_test.cpp");
    EXPECT_EQ(decoded.m_writeFileLine, 1234U);
    EXPECT_EQ(decoded.m_logType, runtime::kInterfaceLogType);
    EXPECT_EQ(decoded.m_logSup, 1U);

    RUNTIME_CORE_SIZE_FREE(buffer, bufferLen);
}

TEST(RuntimeLogMessageTest, LogTypeAndLevelConstantsRemainOrdered)
{
    EXPECT_EQ(runtime::kMinLogType, 0);
    EXPECT_EQ(runtime::kRunLogType, 1);
    EXPECT_EQ(runtime::kInterfaceLogType, 2);
    EXPECT_EQ(runtime::kStatisticLogType, 3);
    EXPECT_EQ(runtime::kMaxLogType, 4);

    EXPECT_LT(runtime::kLevelOff, runtime::kLevelError);
    EXPECT_LT(runtime::kLevelError, runtime::kLevelWarning);
    EXPECT_LT(runtime::kLevelWarning, runtime::kLevelInfo);
    EXPECT_LT(runtime::kLevelInfo, runtime::kLevelFine);
}
