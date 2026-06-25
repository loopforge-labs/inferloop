// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"

#include "runtime_core/project_macros.h"
#include "runtime_core/log.h"

#include "runtime_core/os/os_last_error.h"
#include "runtime_core/utils/bit_utils.h"
#include "runtime_core/os/os_time.h"
#include "runtime_core/os/os_file.h"

#include <sys/mman.h>

runtime::socket::s_size_t runtime::socket::Pread(runtime::socket::handle_type handle, void* buf, std::size_t bufSize, runtime::socket::pos_t offset) noexcept
{
    ssize_t bytesRead;
    do
    {
#ifdef TARGET_32BIT
        bytesRead = ::pread64(handle, buf, bufSize, offset);
#else
        bytesRead = ::pread(handle, buf, bufSize, offset);
#endif
    } while (bytesRead == -1 && errno == EINTR);
    if (bytesRead == -1)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Pread error on fd {}, bufSize {}, offset {}", handle, bufSize, offset);
    }
    return bytesRead;
}

runtime::socket::s_size_t runtime::socket::Pwrite(runtime::socket::handle_type handle, const void* buf, std::size_t bufSize, runtime::socket::pos_t offset) noexcept
{
    ssize_t bytesWritten;
    do
    {
#ifdef TARGET_32BIT
        bytesWritten = ::pwrite64(handle, buf, bufSize, offset);
#else
        bytesWritten = ::pwrite(handle, buf, bufSize, offset);
#endif
    } while (bytesWritten == -1 && errno == EINTR);
    if (bytesWritten == -1)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Pwrite error on fd {}, bufSize {}, offset {}", handle, bufSize, offset);
    }
    return bytesWritten;
}

runtime::socket::s_size_t runtime::socket::Read(runtime::socket::handle_type handle, void* buf, const std::size_t bufSize) noexcept
{
    ssize_t bytesRead;

    // Retry until success or non-EINTR error
    do
    {
        bytesRead = ::read(handle, buf, bufSize);
    } while (bytesRead == -1 && errno == EINTR); // Retry if interrupted by signal

    if (bytesRead == -1)
    {
        // Log error if not EINTR (already handled by retry loop)
        RUNTIME_CORE_SYS_ERROR_LOG("Read error on fd {}, bufSize {}", handle, bufSize);
    }

    // Return bytes read on success
    return bytesRead;
}

runtime::socket::s_size_t runtime::socket::Write(runtime::socket::handle_type handle, const void* buf, const std::size_t bufSize) noexcept
{
    ssize_t bytesWritten;

    // Retry until success or non-EINTR error
    do
    {
        bytesWritten = ::write(handle, buf, bufSize);
    } while (bytesWritten == -1 && errno == EINTR); // Retry if interrupted by signal

    if (bytesWritten == -1)
    {
        // Log error if not EINTR (already handled by retry loop)
        RUNTIME_CORE_SYS_ERROR_LOG("Write error on fd {}, bufSize {}", handle, bufSize);
    }

    // Return bytes written on success
    return bytesWritten;
}

void* runtime::socket::Mmap(const handle_type handle, void* addr, const std::size_t length, const pos_t offset, const bool write, const bool no_sync) noexcept
{
    if (handle == RUNTIME_CORE_INVALID_HANDLE || length == 0)
    {
        errno = EINVAL;
        return nullptr;
    }

    int prot = PROT_READ;
    if (write)
    {
        prot |= PROT_WRITE;
    }

    int flags = MAP_SHARED;
#ifdef MAP_NOSYNC
    if (no_sync)
    {
        flags |= MAP_NOSYNC;
    }
#else
    (void)no_sync;
#endif

    void* p = ::mmap(addr, length, prot, flags, handle, offset);
    if (p == MAP_FAILED)
    {
        return nullptr;
    }
    return p;
}

std::int32_t runtime::socket::Munmap(void* addr, const std::size_t length) noexcept
{
    if (!addr || length == 0)
    {
        return 0;
    }
    return ::munmap(addr, length);
}

std::int32_t runtime::socket::MadviseRandom(void* addr, const std::size_t length) noexcept
{
    if (!addr || length == 0)
    {
        return 0;
    }
#if defined(MADV_RANDOM)
    return ::madvise(addr, length, MADV_RANDOM);
#elif defined(POSIX_MADV_RANDOM)
    return ::posix_madvise(addr, length, POSIX_MADV_RANDOM);
#else
    return 0;
#endif
}

std::int32_t runtime::socket::MsyncSync(void* addr, const std::size_t len) noexcept
{
    if (!addr || len == 0)
    {
        return 0;
    }
    return ::msync(addr, len, MS_SYNC);
}

namespace
{
    // Constants for write operation configuration
    // Benchmark Optimization for SSD/Automotive (High Load Environment):
    // 1. Block Size: 256KB aligns with flash pages and striping.
    // 2. Retry Strategy: Tuned for LoadAvg ~47 and eMMC/SSD GC stalls.
    // Previous aggressive settings (3 retries) are insufficient for high-load/vibration.
    // New settings allow ~3s of tolerance for I/O stalls/interruptions.
    static constexpr runtime::socket::s_size_t WRITE_BLOCK_SIZE = 256 * 1024; 
    static constexpr std::uint32_t MAX_DELAY_MS = 500;            // Increased to accommodate SSD GC spikes
    static constexpr std::uint32_t MAX_RETRIES = 10;              // Increased retry count for high reliability
    static constexpr std::uint32_t INITIAL_DELAY_MS = 5;          // Start with a slightly larger backoff


    /**
     * @brief Wrapper for fdatasync where available, optimizing specifically for SSD endurance.
     * 
     * fdatasync is preferred over fsync for SSDs because it avoids unnecessary 
     * metadata updates (like mtime), reducing Write Amplification Factor (WAF)
     * and extending flash memory lifespan.
     */
    inline int do_data_sync(runtime::socket::handle_type handle)
    {
        return fdatasync(handle);
    }

    /**
     * @brief Write a single block with a robust retry mechanism for automotive environments.
     *
     * This function implements a reliable write strategy with exponential backoff
     * and proper error handling suitable for vehicle environments where vibration,
     * power fluctuations, and other disruptions are common.
     *
     * @param handle Valid file handle.
     * @param buf Data buffer to write.
     * @param bufSize Number of bytes to write.
     * @return Bytes written, or -1 on an unrecoverable error.
     */
    runtime::socket::s_size_t writeSingleBlockWithRetry(runtime::socket::handle_type handle, const char* buf, runtime::socket::s_size_t bufSize) noexcept
    {
        // Track total bytes written
        runtime::socket::s_size_t totalWritten = 0;
        // Track retry attempts
        uint32_t retries = 0;
        // Thread-local random seed for jitter calculation
        // Combines time and TLS address to avoid collision across threads
        static thread_local uint64_t tls_rand_seed = []()
        {
            return static_cast<uint64_t>(
                       std::chrono::steady_clock::now().time_since_epoch().count()) ^
                reinterpret_cast<uintptr_t>(&tls_rand_seed);
        }();

        // Continue attempting to write until the entire buffer is written
        // or an unrecoverable error occurs
        while (totalWritten < bufSize)
        {
            const runtime::socket::s_size_t remaining = bufSize - totalWritten;
            // Keep types consistent - no conversion to size_t
            const runtime::socket::s_size_t written = runtime::socket::Write(handle, buf + totalWritten, static_cast<std::size_t>(remaining));

            // Case 1: Successful write (partial or complete)
            if (written > 0)
            {
                totalWritten += written;
                retries = 0; // Reset retry counter on any progress
                continue;
            }

            // Case 2: Error or zero bytes written
            int err;
            if (written == -1)
            {
                err = errno;
            }
            else
            {
                // For zero bytes written, treat as a retriable condition
                // but don't rely on errno which may be stale
                err = EAGAIN; // Synthetic error code
            }

            // Handle EINTR (Interrupted system call) - retry immediately without backoff
            if (err == EINTR)
            {
                continue;
            }

            // Unrecoverable errors - fail immediately
            if (err == ENXIO || err == EBADF || err == EINVAL)
            {
                RUNTIME_CORE_SYS_ERROR_LOG("Unrecoverable write error: {}", err);
                return -1;
            }

            // Disk full error - fail immediately
            if (err == ENOSPC)
            {
                RUNTIME_CORE_SYS_ERROR_LOG("Disk full error encountered (errno: ENOSPC)");
                return -1;
            }

            // Retriable errors (EIO, EAGAIN, EWOULDBLOCK)
            if (err == EIO || err == EAGAIN || err == EWOULDBLOCK)
            {
                // Check retry limit first before spending time on delay
                if (++retries > MAX_RETRIES)
                {
                    RUNTIME_CORE_SYS_ERROR_LOG("Maximum retries reached during write operation");
                    return -1;
                }

                // Fast jitter generation using SplitMix64 approach
                tls_rand_seed += 0x9E3779B97f4A7C15ull;
                uint32_t jitter = static_cast<uint32_t>(tls_rand_seed >> 24) % 20;

                // Exponential backoff with jitter
                const uint32_t baseDelay = INITIAL_DELAY_MS * (1u << (retries - 1));
                const uint32_t delay = std::min(baseDelay + jitter, MAX_DELAY_MS);

                // Use DEBUG level for retry logs to reduce log volume
                if (written == 0)
                {
                    RUNTIME_CORE_SYS_ERROR_LOG("Zero bytes written, retrying {}/{}, delay {}ms",
                                      retries, MAX_RETRIES, delay);
                }
                else
                {
                    RUNTIME_CORE_SYS_ERROR_LOG("Write error (retryable), retry {}/{}, errno: {}, delay {}ms",
                                      retries, MAX_RETRIES, err, delay);
                }

                runtime::socket::Msleep(delay);
                continue;
            }

            // Unknown errors - fail immediately
            RUNTIME_CORE_SYS_ERROR_LOG("Unexpected write error (errno: {})", err);
            return -1;
        }

        return totalWritten;
    }
} // namespace

/**
 * @brief Batch writes data with robust retry logic for automotive environments.
 *
 * This function splits large writes into optimal-sized blocks and ensures proper
 * data persistence. It's designed to handle the challenges of vehicle environments
 * including vibration and potential power interruptions.
 *
 * Optimized for SSD/Embedded:
 * - Uses 256KB blocks (Parallelism friendly)
 * - Uses fdatasync (Reduces SSD wear)
 *
 * @param handle Valid file handle.
 * @param buf Data buffer to write.
 * @param bufSize Total number of bytes to write.
 * @return Total bytes written, or -1 on error.
 */
runtime::socket::s_size_t runtime::socket::WriteInBatches(const handle_type handle, const void* buf, const std::size_t bufSize) noexcept
{
    // Parameter validation: retained Linux writes treat zero-length requests as success.
    if (buf == nullptr)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Invalid null buffer pointer for write operation");
        return -1;
    }

    // Preserve the retained Linux zero-length write behavior.
    if (bufSize == 0)
    {
        return 0;
    }

    const char* currentBuf = static_cast<const char*>(buf);
    s_size_t totalWritten = 0;
    const s_size_t totalSize = static_cast<s_size_t>(bufSize);

    // Write data in blocks
    const s_size_t blockCap = static_cast<s_size_t>(WRITE_BLOCK_SIZE);
    while (totalWritten < totalSize)
    {
        // Calculate current block size
        const s_size_t remaining = totalSize - totalWritten;
        const s_size_t blockSize = std::min(remaining, blockCap);

        // Write a single block with retry
        const s_size_t blockWritten = writeSingleBlockWithRetry(
            handle,
            currentBuf + totalWritten,
            blockSize // Both are s_size_t, no need for casting
        );

        if (blockWritten == -1)
        {
            RUNTIME_CORE_SYS_ERROR_LOG("Write failed at offset {} after all retries", totalWritten);
            return -1;
        }

        totalWritten += blockWritten;
    }

    // Perform data sync to ensure data persistence - critical for vehicle environments
    // Using do_data_sync (fdatasync) instead of fsync to avoid costly metadata updates
    if (do_data_sync(handle) != 0)
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Data sync failed after writing {} bytes", totalWritten);
        return -1;
    }

    return totalWritten;
}

// (tuning setters rolled back)

/**
 * @brief Ensures data is durably written to storage with retry mechanism.
 *
 * This function attempts to flush file data to physical storage, retrying on
 * temporary failures that might occur in automotive environments due to
 * vibration or power fluctuations.
 *
 * @param handle Valid file handle.
 * @return 0 on success, or -1 on error.
 */
std::int32_t runtime::socket::FsyncWithRetry(const handle_type handle) noexcept
{
    // Thread-local random seed for jitter calculation
    static thread_local uint64_t tls_rand_seed =
        static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());

    for (std::uint32_t retries = 0; retries < MAX_RETRIES; ++retries)
    {
        if (RUNTIME_CORE_LIKELY(runtime::socket::Fsync(handle) == 0))
        {
            return 0; // fsync succeeded
        }

        int err;
        err = errno;

        // Retryable error codes
        if (err == EIO || err == EAGAIN || err == EINTR)
        {
            // Fast jitter generation using SplitMix64 approach
            tls_rand_seed += 0x9E3779B97f4A7C15ull;
            uint32_t jitter = static_cast<uint32_t>(tls_rand_seed >> 24) % 20;

            // Exponential backoff with jitter
            const uint32_t baseDelay = INITIAL_DELAY_MS * (1u << retries);
            const uint32_t delay = std::min(baseDelay + jitter, MAX_DELAY_MS);

            // Use DEBUG level for retry logs
            RUNTIME_CORE_SYS_ERROR_LOG("Fsync failed (errno: {}), attempt {}/{}, retrying after {}ms",
                              err, retries + 1, MAX_RETRIES, delay);

            runtime::socket::Msleep(delay);
            continue;
        }

        // Non-retryable error, fail immediately
        RUNTIME_CORE_SYS_ERROR_LOG("Fsync failed due to non-retryable error (errno: {})", err);
        return -1;
    }

    // Log error after exhausting all retries
    RUNTIME_CORE_SYS_ERROR_LOG("Fsync failed after {} retries", MAX_RETRIES);
    return -1;
}

/**
 * @brief Write to a file at a specific offset with retry mechanism.
 * @param handle Valid file handle.
 * @param buf Data buffer to write.
 * @param bufSize Number of bytes to write.
 * @param offset Position in the file where writing should start.
 * @return Bytes written on success, or -1 on error.
 */
runtime::socket::s_size_t runtime::socket::PwriteWithRetry(const handle_type handle, const void* buf, const std::size_t bufSize, pos_t offset) noexcept
{
    for (std::uint32_t retries = 0; retries < MAX_RETRIES; ++retries)
    {
        const s_size_t result = Pwrite(handle, buf, bufSize, offset);

        if (RUNTIME_CORE_LIKELY(result == static_cast<runtime::socket::s_size_t>(bufSize)))
        {
            return result; // Write succeeded, return result
        }

        if (result == -1 && (errno == EIO || errno == EAGAIN))
        {
            // For retryable error codes, retry with exponential backoff.
            RUNTIME_CORE_RUN_DEBUG_LOG("Pwrite failed on attempt {} at offset {}, retrying...", retries + 1, static_cast<long long>(offset));
            runtime::socket::Msleep(std::min(INITIAL_DELAY_MS * (1 << retries), MAX_DELAY_MS));
        }
        else
        {
            // Non-retryable error, return immediately.
            RUNTIME_CORE_RUN_ERROR_LOG("Pwrite failed due to non-retryable error (errno: {}) on attempt {} at offset: {}.", errno, retries + 1, offset);
            return -1;
        }
    }

    RUNTIME_CORE_RUN_ERROR_LOG("Pwrite failed after {} retries, offset: {}", MAX_RETRIES, offset);
    return -1;
}

/**
 * @brief Write function with retry mechanism (simple version).
 * @param handle Valid file handle.
 * @param buf Data buffer to write.
 * @param bufSize Number of bytes to write.
 * @return Bytes written, or -1 on error.
 */
runtime::socket::s_size_t runtime::socket::WriteWithRetry(const handle_type handle, const void* buf, const std::size_t bufSize) noexcept
{
    for (std::uint32_t retries = 0; retries < MAX_RETRIES; ++retries)
    {
        const s_size_t result = Write(handle, buf, bufSize);

        if (RUNTIME_CORE_LIKELY(result == static_cast<runtime::socket::s_size_t>(bufSize)))
        {
            return result; // Write succeeded; return number of bytes written.
        }
        if (result == -1 && (errno == EIO || errno == EAGAIN))
        {
            RUNTIME_CORE_RUN_DEBUG_LOG("Write failed due to I/O error on attempt {}, retrying...", retries + 1);
            runtime::socket::Msleep(std::min(INITIAL_DELAY_MS * (1 << retries), MAX_DELAY_MS));
        }
        else
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Write failed due to non-retryable error (errno: {}) on attempt {}.", errno, retries + 1);
            return -1;
        }
    }

    RUNTIME_CORE_RUN_ERROR_LOG("Write failed after {} retries.", MAX_RETRIES);
    return -1;
}
