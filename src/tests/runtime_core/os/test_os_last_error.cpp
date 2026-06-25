// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <cerrno>
#include <cstring>
#include <string>

#include <gtest/gtest.h>

#include "runtime_core/log.h"
#include "runtime_core/os/os_last_error.h"
#include "runtime_core/socket/socket_common.h"
#include "runtime_core/socket/socket_view.h"

namespace
{
    class LogReadyGuard
    {
    public:
        LogReadyGuard() noexcept
            : wasReady_(runtime::isLogInitialized())
        {
        }

        ~LogReadyGuard() noexcept
        {
            if (wasReady_)
            {
                runtime::MarkLogInitialized();
            }
            else
            {
                runtime::MarkLogUninitialized();
            }
        }

    private:
        bool wasReady_{false};
    };
}

TEST(OsLastErrorTest, SetGetAndFormatErrorStringWorkForNormalAndEdgeBuffers)
{
    runtime::socket::setLastError(ENOENT);
    EXPECT_EQ(runtime::socket::getLastError(), ENOENT);

    char buffer[256] = {};
    runtime::socket::formatErrorString(ENOENT, buffer, sizeof(buffer));
    EXPECT_NE(std::string(buffer).find("No such file"), std::string::npos);

    char tiny[1] = {'x'};
    runtime::socket::formatErrorString(EINVAL, tiny, sizeof(tiny));
    EXPECT_EQ(tiny[0], '\0');

    runtime::socket::formatErrorString(EINVAL, nullptr, 16U);
    runtime::socket::formatErrorString(EINVAL, buffer, 0U);
}

TEST(OsLastErrorTest, LogLastErrorAppendsErrnoDetailsInFallbackMode)
{
    LogReadyGuard guard;
    runtime::MarkLogUninitialized();
    runtime::socket::setLastError(EACCES);

    testing::internal::CaptureStdout();
    runtime::socket::logLastError(
        runtime::SLogParam{runtime::kRunLogType, runtime::kLevelError, 77U, 0U, sizeof("test") - 1U, "test"},
        "open {} failed",
        "config");
    const std::string captured = testing::internal::GetCapturedStdout();

    EXPECT_NE(captured.find("open config failed"), std::string::npos);
    EXPECT_NE(captured.find("Last error code: 13"), std::string::npos);
    EXPECT_NE(captured.find("Permission denied"), std::string::npos);
}

TEST(SocketViewCommonTest, SocketViewReflectsHandleAndCloseModeIsStable)
{
    const runtime::socket::SocketView invalidView;
    EXPECT_EQ(invalidView.getHandle(), RUNTIME_CORE_INVALID_HANDLE);
    EXPECT_FALSE(invalidView.isValid());
    EXPECT_FALSE(static_cast<bool>(invalidView));

    const runtime::socket::SocketView validView(123);
    EXPECT_EQ(validView.getHandle(), 123);
    EXPECT_EQ(validView.nativeHandle(), 123);
    EXPECT_TRUE(validView.isValid());
    EXPECT_TRUE(static_cast<bool>(validView));

    EXPECT_EQ(static_cast<int>(runtime::socket::CloseMode::Graceful), 0);
    EXPECT_EQ(static_cast<int>(runtime::socket::CloseMode::Immediate), 1);
}
