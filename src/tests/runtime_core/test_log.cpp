// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

        #include <cerrno>
        #include <string>

        #include <gtest/gtest.h>

        #include "runtime_core/log.h"
        #include "runtime_core/os/os_last_error.h"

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

        TEST(LogTest, FallbackRunMacroWritesFormattedMessageToStdout)
        {
            LogReadyGuard guard;
            runtime::MarkLogUninitialized();

            testing::internal::CaptureStdout();
            RUNTIME_CORE_RUN_ERROR_LOG("run message {}", 7);
            const std::string captured = testing::internal::GetCapturedStdout();

            EXPECT_NE(captured.find("run message 7"), std::string::npos);
            EXPECT_FALSE(captured.empty());
            EXPECT_EQ(captured.back(), '\n');
        }

        TEST(LogTest, FallbackSysErrorMacroAppendsErrnoDetails)
        {
            LogReadyGuard guard;
            runtime::MarkLogUninitialized();
            runtime::socket::setLastError(ENOENT);

            testing::internal::CaptureStdout();
            RUNTIME_CORE_SYS_ERROR_LOG("socket open failed for {}", "test");
            const std::string captured = testing::internal::GetCapturedStdout();

            EXPECT_NE(captured.find("socket open failed for test"), std::string::npos);
            EXPECT_NE(captured.find("Last error code: 2"), std::string::npos);
            EXPECT_NE(captured.find("No such file"), std::string::npos);
        }

        TEST(LogTest, DebugMacroCompilesAndMatchesCurrentBuildMode)
        {
            LogReadyGuard guard;
            runtime::MarkLogUninitialized();

            testing::internal::CaptureStdout();
            RUNTIME_CORE_RUN_DEBUG_LOG("debug path {}", 1);
            const std::string captured = testing::internal::GetCapturedStdout();

#if defined(NDEBUG)
            EXPECT_TRUE(captured.empty());
#else
            EXPECT_NE(captured.find("debug path 1"), std::string::npos);
#endif
        }
