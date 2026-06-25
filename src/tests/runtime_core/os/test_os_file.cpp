// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include <array>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>
#include <sys/mman.h>
#include <unistd.h>

#include <gtest/gtest.h>

#include "runtime_core/os/os_file.h"

namespace
{
    class TempFile final
    {
    public:
        TempFile()
        {
            std::array<char, 64> pattern{};
            std::snprintf(pattern.data(), pattern.size(), "/tmp/inferloop-os-file-XXXXXX");
            const int fd = ::mkstemp(pattern.data());
            EXPECT_NE(fd, -1);
            if (fd != -1)
            {
                ::close(fd);
                path = pattern.data();
            }
        }

        ~TempFile()
        {
            if (!path.empty())
            {
                ::unlink(path.c_str());
            }
        }

        std::string renamedPath() const
        {
            return path + ".renamed";
        }

        std::string path;
    };
}

TEST(OsFileTest, OpenReadWriteSeekRenameAndRemoveWorkForLocalFiles)
{
    TempFile temp;
    ASSERT_FALSE(temp.path.empty());
    ASSERT_TRUE(runtime::socket::isFileExists(temp.path.c_str()));

    const auto handle = runtime::socket::Open(temp.path.c_str(), O_RDWR | O_TRUNC);
    ASSERT_NE(handle, RUNTIME_CORE_INVALID_HANDLE);

    constexpr char text[] = "hello-file";
    ASSERT_EQ(runtime::socket::Write(handle, text, sizeof(text) - 1U), static_cast<ssize_t>(sizeof(text) - 1U));
    ASSERT_EQ(runtime::socket::Seek(handle, 0, SEEK_SET), 0);

    char buffer[16] = {};
    ASSERT_EQ(runtime::socket::Read(handle, buffer, sizeof(text) - 1U), static_cast<ssize_t>(sizeof(text) - 1U));
    EXPECT_STREQ(buffer, text);

    struct stat st{};
    ASSERT_EQ(runtime::socket::fstat(handle, &st), 0);
    EXPECT_EQ(static_cast<std::size_t>(st.st_size), sizeof(text) - 1U);

    runtime::socket::Close(handle);

    const std::string renamed = temp.renamedPath();
    ASSERT_EQ(runtime::socket::Rename(temp.path.c_str(), renamed.c_str()), 0);
    EXPECT_FALSE(runtime::socket::isFileExists(temp.path.c_str()));
    EXPECT_TRUE(runtime::socket::isFileExists(renamed.c_str()));

    ASSERT_EQ(runtime::socket::Remove(renamed.c_str()), 0);
    EXPECT_FALSE(runtime::socket::isFileExists(renamed.c_str()));
    temp.path.clear();
}

TEST(OsFileTest, PreadPwriteTruncateAndRetryHelpersOperateOnSameFile)
{
    TempFile temp;
    ASSERT_FALSE(temp.path.empty());

    const auto handle = runtime::socket::Open(temp.path.c_str(), O_RDWR | O_TRUNC);
    ASSERT_NE(handle, RUNTIME_CORE_INVALID_HANDLE);

    constexpr char initial[] = "abcdef";
    ASSERT_EQ(runtime::socket::WriteWithRetry(handle, initial, sizeof(initial) - 1U), static_cast<ssize_t>(sizeof(initial) - 1U));
    ASSERT_EQ(runtime::socket::Pwrite(handle, "ZZ", 2U, 2), 2);
    ASSERT_EQ(runtime::socket::PwriteWithRetry(handle, "XY", 2U, 4), 2);

    char buffer[8] = {};
    ASSERT_EQ(runtime::socket::Pread(handle, buffer, 6U, 0), 6);
    EXPECT_EQ(std::string(buffer, 6U), "abZZXY");

    ASSERT_EQ(runtime::socket::Truncate(handle, 4U), 0);
    ASSERT_EQ(runtime::socket::Seek(handle, 0, SEEK_END), 4);
    ASSERT_EQ(runtime::socket::Fsync(handle), 0);
    ASSERT_EQ(runtime::socket::Fdatasync(handle), 0);
    ASSERT_EQ(runtime::socket::FsyncWithRetry(handle), 0);

    runtime::socket::Close(handle);
}

TEST(OsFileTest, MmapMsyncAndMunmapExposeWritableSharedMapping)
{
    TempFile temp;
    ASSERT_FALSE(temp.path.empty());

    const auto handle = runtime::socket::Open(temp.path.c_str(), O_RDWR | O_TRUNC);
    ASSERT_NE(handle, RUNTIME_CORE_INVALID_HANDLE);
    ASSERT_EQ(runtime::socket::WriteInBatches(handle, "12345678", 8U), 8);

    void* mapped = runtime::socket::Mmap(handle, nullptr, 8U, 0, true, false);
    ASSERT_NE(mapped, nullptr);

    auto* text = static_cast<char*>(mapped);
    text[0] = 'A';
    text[1] = 'B';

    EXPECT_EQ(runtime::socket::Msync(mapped, 8U, MS_SYNC), 0);
    EXPECT_EQ(runtime::socket::MsyncSync(mapped, 8U), 0);
    EXPECT_EQ(runtime::socket::MadviseRandom(mapped, 8U), 0);
    EXPECT_EQ(runtime::socket::Munmap(mapped, 8U), 0);
    EXPECT_EQ(runtime::socket::Munmap(nullptr, 0U), 0);

    ASSERT_EQ(runtime::socket::Seek(handle, 0, SEEK_SET), 0);
    char verify[9] = {};
    ASSERT_EQ(runtime::socket::Read(handle, verify, 8U), 8);
    EXPECT_EQ(std::string(verify, 8U), "AB345678");

    runtime::socket::Close(handle);
}

TEST(OsFileTest, InvalidInputsReturnSafeFailureValues)
{
    char byte = 0;
    EXPECT_EQ(runtime::socket::Open("/tmp/definitely-not-existing/inferloop", O_RDONLY), RUNTIME_CORE_INVALID_HANDLE);
    EXPECT_EQ(runtime::socket::Read(RUNTIME_CORE_INVALID_HANDLE, &byte, 1U), -1);
    EXPECT_EQ(runtime::socket::Write(RUNTIME_CORE_INVALID_HANDLE, &byte, 1U), -1);
    EXPECT_EQ(runtime::socket::WriteInBatches(RUNTIME_CORE_INVALID_HANDLE, nullptr, 0U), -1);
    EXPECT_EQ(runtime::socket::Mmap(RUNTIME_CORE_INVALID_HANDLE, nullptr, 0U, 0, false, false), nullptr);
    EXPECT_FALSE(runtime::socket::isFileExists(nullptr));
    runtime::socket::Close(RUNTIME_CORE_INVALID_HANDLE);
}
