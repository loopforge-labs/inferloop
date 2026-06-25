// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

/**
 * @file os_file.h
 * @brief File I/O operations for the Linux runtime
 *
 * @details Provides platform-agnostic APIs for file operations including:
 *   - File open/close
 *   - Sequential and random I/O (read, write, pread, pwrite)
 *   - File positioning and truncation
 *   - File synchronization
 *   - Robust write operations with retry logic
 *
 * @note All functions use UTF-8 encoding for file paths.
 */
#pragma once

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "runtime_core/export.h"

#ifndef O_BINARY
#define O_BINARY 0
#endif
#ifndef O_TEXT
#define O_TEXT 0
#endif

#include "runtime_core/os/os_def.h"

namespace runtime::socket
{
    /**
     * @brief Opens a file with specified mode flags
     * @param filename File path (UTF-8 encoding)
     * @param mode Open mode flags (O_RDONLY, O_WRONLY, O_RDWR, O_CREAT, O_TRUNC, etc.)
     * @return Valid file handle on success, RUNTIME_CORE_INVALID_HANDLE on failure
     *
     * @note Uses open(2) with the specified mode flags
     */
    RUNTIME_CORE_OS_INLINE handle_type Open(const char* filename, std::int32_t mode) noexcept;

    /**
     * @brief Opens a file with specified mode flags and permissions
     * @param filename File path (UTF-8 encoding)
     * @param mode Open mode flags
     * @param perms File permissions (used when creating files, e.g. 0644)
     * @return Valid file handle on success, RUNTIME_CORE_INVALID_HANDLE on failure
     */
    RUNTIME_CORE_OS_INLINE handle_type Open(const char* filename, std::int32_t mode, std::int32_t perms) noexcept;

    /**
     * @brief Gets file status information
     * @param handle Valid file handle
     * @param st Pointer to stat structure to fill
     * @return 0 on success, -1 on failure
     *
     * @note Direct wrapper for fstat(2)
     */
    RUNTIME_CORE_OS_INLINE std::int32_t fstat(handle_type handle, struct stat* st) noexcept;

    /**
     * @brief Closes a file handle
     * @param handle File handle to close (may be RUNTIME_CORE_INVALID_HANDLE)
     *
     * @note Safe to call with RUNTIME_CORE_INVALID_HANDLE (no-op)
     * @note Uses close(2)
     */
    RUNTIME_CORE_OS_INLINE void Close(handle_type handle) noexcept;

    /**
     * @brief Reads data from file at specified offset without changing file position
     * @param handle Valid file handle
     * @param buf Buffer to read into
     * @param bufSize Number of bytes to read
     * @param offset File offset to read from
     * @return Number of bytes read on success, -1 on failure
     *
     * @note Thread-safe: Does not change the file position
     * @note Uses pread(2) (atomic operation)
     */
    RUNTIME_CORE_EXPORT s_size_t Pread(handle_type handle, void* buf, std::size_t bufSize, pos_t offset) noexcept;

    /**
     * @brief Writes data to file at specified offset without changing file position
     * @param handle Valid file handle
     * @param buf Buffer to write from
     * @param bufSize Number of bytes to write
     * @param offset File offset to write to
     * @return Number of bytes written on success, -1 on failure
     *
     * @note Thread-safe: Does not change the file position
     * @note Uses pwrite(2) (atomic operation)
     */
    RUNTIME_CORE_EXPORT s_size_t Pwrite(handle_type handle, const void* buf, std::size_t bufSize, pos_t offset) noexcept;

    /**
     * @brief Reads data from file at current position
     * @param handle Valid file handle
     * @param buf Buffer to read into
     * @param bufSize Number of bytes to read
     * @return Number of bytes read on success, -1 on failure
     *
     * @note Unix: Automatically retries on EINTR (signal interruption)
     * @note May return less than bufSize bytes (not an error, e.g., EOF)
     */
    RUNTIME_CORE_EXPORT s_size_t Read(handle_type handle, void* buf, std::size_t bufSize) noexcept;

    /**
     * @brief Writes data to file at current position
     * @param handle Valid file handle
     * @param buf Buffer to write from
     * @param bufSize Number of bytes to write
     * @return Number of bytes written on success, -1 on failure
     *
     * @note Unix: Automatically retries on EINTR (signal interruption)
     * @note May return less than bufSize bytes (partial write, not necessarily an error)
     */
    RUNTIME_CORE_EXPORT s_size_t Write(handle_type handle, const void* buf, std::size_t bufSize) noexcept;

    /**
     * @brief Sets file position for next read/write operation
     * @param handle Valid file handle
     * @param offset Offset value
     * @param whence Reference point (SEEK_SET, SEEK_CUR, SEEK_END)
     * @return New file position on success, -1 on failure
     *
     * @note Uses lseek(2) or lseek64(2) for 32-bit builds
     */
    RUNTIME_CORE_OS_INLINE pos_t Seek(handle_type handle, pos_t offset, std::int32_t whence) noexcept;

    /**
     * @brief Truncates file to specified length
     * @param handle Valid file handle
     * @param length New file length in bytes
     * @return 0 on success, -1 on failure
     *
     * @note Uses ftruncate(2)
     */
    RUNTIME_CORE_OS_INLINE std::int32_t Truncate(handle_type handle, std::uint64_t length) noexcept;

    /**
     * @brief Synchronizes file data to disk
     * @param handle Valid file handle
     * @return 0 on success, -1 on failure
     *
     * @note Uses fsync(2)
     * @note Does NOT guarantee directory metadata sync (use fsync on directory fd for that)
     */
    RUNTIME_CORE_OS_INLINE std::int32_t Fsync(handle_type handle) noexcept;

    /**
     * @brief Synchronize file data (not necessarily metadata) to disk.
     * @param handle Valid file handle
     * @return 0 on success, -1 on failure
     *
     * @note Wraps fdatasync(2)
     */
    RUNTIME_CORE_OS_INLINE std::int32_t Fdatasync(handle_type handle) noexcept;

    /**
     * @brief Synchronize a mapped memory range to the backing store.
     * @param addr Start address of mapping
     * @param len Length in bytes
     * @param flags Mapping flags such as MS_SYNC / MS_ASYNC
     * @return 0 on success, -1 on failure
     */
    RUNTIME_CORE_OS_INLINE std::int32_t Msync(void* addr, std::size_t len, std::int32_t flags) noexcept;

    /**
     * @brief Synchronous msync wrapper (MS_SYNC semantics).
     * @return 0 on success, -1 on failure
     */
    RUNTIME_CORE_EXPORT std::int32_t MsyncSync(void* addr, std::size_t len) noexcept;

    /**
     * @brief Maps a file region into memory (shared mapping).
     * @param handle File handle
     * @param addr Desired mapping address (may be nullptr)
     * @param length Mapping length in bytes
     * @param offset File offset in bytes
     * @param write True for read-write mapping, false for read-only
     * @param no_sync Hint to use "no sync" mapping flags when available (best-effort)
     * @return Mapped address on success, nullptr on failure
     *
     * @note Implemented via mmap(MAP_SHARED); uses MAP_NOSYNC when available and requested
     */
    RUNTIME_CORE_EXPORT void* Mmap(handle_type handle, void* addr, std::size_t length, pos_t offset, bool write, bool no_sync) noexcept;

    /**
     * @brief Unmaps a previously mapped region.
     * @param addr Mapping address (may be nullptr)
     * @param length Mapping length in bytes
     * @return 0 on success, -1 on failure
     */
    RUNTIME_CORE_EXPORT std::int32_t Munmap(void* addr, std::size_t length) noexcept;

    /**
     * @brief Best-effort hint to treat the mapping as random-access (disable readahead).
     * @return 0 on success (or if unsupported/no-op), -1 on failure
     */
    RUNTIME_CORE_EXPORT std::int32_t MadviseRandom(void* addr, std::size_t length) noexcept;

    /**
     * @brief Checks if a file exists
     * @param filename File path (UTF-8)
     * @return true if file exists, false otherwise
     *
     * @note Uses access(2) with F_OK
     */
    RUNTIME_CORE_OS_INLINE bool isFileExists(const char* filename) noexcept;

    /**
     * @brief Removes a file
     * @param filename File path (UTF-8)
     * @return 0 on success, -1 on failure
     */
    RUNTIME_CORE_OS_INLINE std::int32_t Remove(const char* filename) noexcept;

    /**
     * @brief Renames a file
     * @param oldname Current file path (UTF-8)
     * @param newname New file path (UTF-8)
     * @return 0 on success, -1 on failure
     */
    RUNTIME_CORE_OS_INLINE std::int32_t Rename(const char* oldname, const char* newname) noexcept;

    /**
     * @brief Writes data in batches with robust retry mechanism
     * @param handle Valid file handle
     * @param buf Data buffer to write
     * @param bufSize Total bytes to write
     * @return Total bytes written on success, -1 on error
     *
     * @details This function:
     *   - Splits large writes into 512KB blocks
     *   - Retries on transient errors (EIO, EAGAIN)
     *   - Uses exponential backoff with jitter
     *   - Performs fsync after successful write
     *
     * @note Designed for automotive and industrial environments
     * @note Handles power fluctuations and vibration scenarios
     */
    RUNTIME_CORE_EXPORT s_size_t WriteInBatches(handle_type handle, const void* buf, std::size_t bufSize) noexcept;

    /**
     * @brief Synchronizes file to disk with retry mechanism
     * @param handle Valid file handle
     * @return 0 on success, -1 on failure after retries
     *
     * @note Retries up to 3 times on EIO, EAGAIN, EINTR
     * @note Uses exponential backoff with jitter (1ms to 100ms)
     */
    RUNTIME_CORE_EXPORT std::int32_t FsyncWithRetry(handle_type handle) noexcept;

    /**
     * @brief Writes data at offset with retry mechanism
     * @param handle Valid file handle
     * @param buf Data buffer
     * @param bufSize Bytes to write
     * @param offset File offset
     * @return Bytes written on success, -1 on failure
     *
     * @note Retries up to 3 times on EIO, EAGAIN
     */
    RUNTIME_CORE_EXPORT s_size_t PwriteWithRetry(handle_type handle, const void* buf, std::size_t bufSize, pos_t offset) noexcept;

    /**
     * @brief Writes data with retry mechanism
     * @param handle Valid file handle
     * @param buf Data buffer
     * @param bufSize Bytes to write
     * @return Bytes written on success, -1 on failure
     *
     * @note Retries up to 3 times on EIO, EAGAIN
     */
    RUNTIME_CORE_EXPORT s_size_t WriteWithRetry(handle_type handle, const void* buf, std::size_t bufSize) noexcept;
} // namespace runtime::socket

#include "runtime_core/os/os_file.inl"
