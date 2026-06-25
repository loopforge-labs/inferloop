// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"

#include <sys/stat.h>
#include <sys/mman.h>
#include <unistd.h>

inline runtime::socket::handle_type runtime::socket::Open(const char* filename, std::int32_t mode) noexcept
{
    return ::open(filename, mode, S_IRUSR | S_IWUSR);
}

inline runtime::socket::handle_type runtime::socket::Open(const char* filename, std::int32_t mode, std::int32_t perms) noexcept
{
    return ::open(filename, mode, perms);
}

inline std::int32_t runtime::socket::fstat(runtime::socket::handle_type handle, struct stat* st) noexcept
{
    return ::fstat(handle, st);
}

inline void runtime::socket::Close(runtime::socket::handle_type handle) noexcept
{
    if (RUNTIME_CORE_INVALID_HANDLE != handle)
    {
        ::close(handle);
    }
}

inline runtime::socket::pos_t runtime::socket::Seek(runtime::socket::handle_type handle, runtime::socket::pos_t offset, std::int32_t whence) noexcept
{
#ifdef TARGET_32BIT
    return ::lseek64(handle, offset, whence);
#else
    return ::lseek(handle, offset, whence);
#endif // TARGET_32BIT
}

inline std::int32_t runtime::socket::Truncate(runtime::socket::handle_type handle, std::uint64_t length) noexcept
{
    return ::ftruncate(handle, static_cast<runtime::socket::pos_t>(length));
}

inline std::int32_t runtime::socket::Fsync(handle_type handle) noexcept
{
    return ::fsync(handle);
}

inline std::int32_t runtime::socket::Fdatasync(handle_type handle) noexcept
{
    return ::fdatasync(handle);
}

inline std::int32_t runtime::socket::Msync(void* addr, std::size_t len, std::int32_t flags) noexcept
{
    return ::msync(addr, len, flags);
}

inline bool runtime::socket::isFileExists(const char* filename) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(filename == nullptr))
    {
        return false;
    }
    return access(filename, F_OK) == 0;
}

inline std::int32_t runtime::socket::Remove(const char* filename) noexcept
{
    return ::unlink(filename);
}

inline std::int32_t runtime::socket::Rename(const char* oldname, const char* newname) noexcept
{
    return ::rename(oldname, newname);
}
