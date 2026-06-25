// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/container/runtime_string.h"
#include "runtime_core/allocator.h"

#include "runtime_core/comm_def.h"
#include "runtime_core/project_assert.h"
#include "runtime_core/os/os_last_error.h"
#include "runtime_core/utils/string_utils.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <fmt/format.h>

#include "runtime_core/log.h"

// Default constructor creating an empty string
runtime::RuntimeString::RuntimeString() noexcept
{
    InitializeEmptySSO();
}

// Copy constructor
runtime::RuntimeString::RuntimeString(const runtime::RuntimeString& str) noexcept
{
    InitializeEmptySSO();
    Assign(str.c_str(), str.Size());
}

// Constructor with repeated character
runtime::RuntimeString::RuntimeString(const std::size_t count, const char ch) noexcept
{
    // Input validation: prevent integer overflow and excessive allocation
    if (RUNTIME_CORE_UNLIKELY(count == 0))
    {
        InitializeEmptySSO();
        return;
    }

    // Overflow guard for count + 1
    if (RUNTIME_CORE_UNLIKELY(count > SIZE_MAX - 1))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Constructor(count,ch): count too large, count={}", count);
        InitializeEmptySSO();
        return;
    }

    const std::size_t requiredCapacity = count + 1;

    if (requiredCapacity <= SSO_BUFFER_SIZE)
    {
        // Direct SSO buffer operation for better performance
        char* ssoPtr = getSSoPtr();
        std::memset(ssoPtr, ch, count);
        ssoPtr[count] = '\0';
        setSSOSize(count);
    }
    else
    {
        const std::size_t allocCapacity = CalculateGrowthCapacity(SSO_BUFFER_SIZE, requiredCapacity);
        char* ptr = static_cast<char*>(DoAllocate(allocCapacity));

        if (ptr)
        {
            std::memset(ptr, ch, count);
            ptr[count] = '\0';
            InitializeFromHeapStorage(ptr, allocCapacity, count);
        }
        else
        {
            RUNTIME_CORE_SYS_ERROR_LOG("Memory allocation failed: {} bytes", allocCapacity);
            InitializeEmptySSO();
        }
    }
}

// Move constructor
runtime::RuntimeString::RuntimeString(runtime::RuntimeString&& str) noexcept
{
    if (str.isUsingHeap())
    {
        // Move heap memory ownership using atomic API
        InitializeFromHeapStorage(str.getHeapPtr(), str.getHeapCapacity(), str.getHeapSize());
    }
    else
    {
        // Move SSO content using atomic API
        InitializeFromSSOStorage(str.getSSoPtr(), str.getSSOSize());
    }

    // Reset source to empty SSO state using atomic API
    // No free is needed here because ownership was transferred above.
    str.InitializeEmptySSO();
}

// Single character constructor
runtime::RuntimeString::RuntimeString(const char c) noexcept
{
    // Direct SSO buffer operation - more efficient than temporary array + memcpy
    char* ssoPtr = getSSoPtr();

    ssoPtr[0] = c;
    ssoPtr[1] = '\0';
    setSSOSize(1);
}

// C-string constructor
runtime::RuntimeString::RuntimeString(const char* psz) noexcept
    : runtime::RuntimeString(psz, psz ? std::strlen(psz) : 0)
{
}

// std::string constructor
runtime::RuntimeString::RuntimeString(const std::string& str) noexcept
    : runtime::RuntimeString(str.c_str(), str.size())
{
}

// std::string_view constructor
runtime::RuntimeString::RuntimeString(const std::string_view& str) noexcept
    : runtime::RuntimeString(str.data(), str.size())
{
}

// RuntimeStringView constructor
runtime::RuntimeString::RuntimeString(const RuntimeStringView& strView) noexcept
    : runtime::RuntimeString(strView.data(), strView.size())
{
}

// Substring constructor from string_view
runtime::RuntimeString::RuntimeString(const std::string_view& sv, const std::size_t pos, const std::size_t count) noexcept
{
    // Handle empty string_view, null data, or out-of-bounds position
    if (RUNTIME_CORE_UNLIKELY(sv.empty() || sv.data() == nullptr || pos >= sv.size()))
    {
        InitializeEmptySSO();
        return;
    }

    // Calculate the effective count, respecting npos and bounds
    const std::size_t remainingLength = sv.size() - pos;
    const std::size_t effectiveCount = (count == npos) ? remainingLength : std::min(count, remainingLength);

    // Handle empty result case
    if (RUNTIME_CORE_UNLIKELY(effectiveCount == 0))
    {
        InitializeEmptySSO();
        return;
    }

    // Overflow guard for len + 1 (keep consistent with other constructors)
    if (RUNTIME_CORE_UNLIKELY(effectiveCount > SIZE_MAX - 1))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Constructor(sv,pos,count): length too large, len={}", effectiveCount);
        InitializeEmptySSO();
        return;
    }

    // Direct assignment for better performance - avoid temporary object creation
    Assign(sv.data() + pos, effectiveCount);
}

// clang-format off
// Core constructor from character array with length
runtime::RuntimeString::RuntimeString(const char* src, const std::size_t len) noexcept
{
	// Handle empty input cases
	if (RUNTIME_CORE_UNLIKELY(!src || !len))
	{
		InitializeEmptySSO();
		return;
	}

	// Overflow guard for len + 1
	if (RUNTIME_CORE_UNLIKELY(len > SIZE_MAX - 1))
	{
		RUNTIME_CORE_RUN_ERROR_LOG("Constructor(src,len): length too large, len={}", len);
		InitializeEmptySSO();
		return;
	}

	// Calculate required capacity including null terminator
	const std::size_t needCap = len + 1;

	// SSO path for small strings - use parent class atomic operations
	if (RUNTIME_CORE_LIKELY(needCap <= SSO_BUFFER_SIZE))
	{
		InitializeFromSSOStorage(src, len);
		return;
	}

	// Heap path for large strings - calculate optimal capacity
	const std::size_t allocCapacity = CalculateGrowthCapacity(SSO_BUFFER_SIZE, needCap);
	char* ptr = static_cast<char*>(DoAllocate(allocCapacity));

	if (ptr) RUNTIME_CORE_LIKELY_ATTR
	{
		std::memcpy(ptr, src, len);
		ptr[len] = '\0';
		InitializeFromHeapStorage(ptr, allocCapacity, len);
	}
	else RUNTIME_CORE_UNLIKELY_ATTR
	{
		RUNTIME_CORE_SYS_ERROR_LOG("Memory allocation failed: {} bytes", allocCapacity);
		InitializeEmptySSO();
	}
}
// clang-format on

// Destructor
runtime::RuntimeString::~RuntimeString() noexcept
{
    Release();
}

// Copy assignment operator
runtime::RuntimeString& runtime::RuntimeString::operator=(const runtime::RuntimeString& str) noexcept
{
    if (RUNTIME_CORE_LIKELY(this != &str))
    {
        Assign(str.c_str(), str.Size());
    }

    return *this;
}

// C-string assignment operator
runtime::RuntimeString& runtime::RuntimeString::operator=(const char* psz) noexcept
{
    if (RUNTIME_CORE_LIKELY(psz))
    {
        Assign(psz, std::strlen(psz));
    }
    else
    {
        // Handle nullptr case, clear the string
        Clear();
    }

    return *this;
}

// RuntimeStringView assignment operator
runtime::RuntimeString& runtime::RuntimeString::operator=(const RuntimeStringView& strView) noexcept
{
    Assign(strView.data(), strView.size());
    return *this;
}

// C-string append operator
runtime::RuntimeString& runtime::RuntimeString::operator+=(const char* psz) noexcept
{
    if (RUNTIME_CORE_LIKELY(psz))
    {
        Append(psz, std::strlen(psz));
    }

    return *this;
}

// Move assignment operator.
runtime::RuntimeString& runtime::RuntimeString::operator=(runtime::RuntimeString&& str) noexcept
{
    if (RUNTIME_CORE_LIKELY(this != &str))
    {
        if (isUsingHeap())
        {
            DoFree(getHeapPtr(), getHeapCapacity());
        }

        if (str.isUsingHeap())
        {
            InitializeFromHeapStorage(str.getHeapPtr(), str.getHeapCapacity(), str.getHeapSize());
        }
        else
        {
            InitializeFromSSOStorage(str.getSSoPtr(), str.getSSOSize());
        }

        str.InitializeEmptySSO();
    }

    return *this;
}

// Equality comparison with C-string
bool runtime::RuntimeString::operator==(const char* psz) const noexcept
{
    // Get current string size
    const bool usingHeap = isUsingHeap();
    const std::size_t size = usingHeap ? getHeapSize() : getSSOSize();

    // Handle nullptr case (nullptr == "" in our semantics)
    if (RUNTIME_CORE_UNLIKELY(psz == nullptr))
    {
        return size == 0;
    }

    // Handle empty string case efficiently
    if (RUNTIME_CORE_UNLIKELY(size == 0))
    {
        return *psz == '\0'; // True if psz points to empty string
    }

    // For non-empty strings, compare length first to avoid unnecessary comparison
    // Compare length first for early rejection
    if (RUNTIME_CORE_UNLIKELY(size != std::strlen(psz)))
    {
        return false; // Different lengths means definitely not equal
    }

    // Compare content for equal-length strings (most common path)
    const char* thisStr = usingHeap ? getHeapPtr() : getSSoPtr();
    return 0 == std::memcmp(thisStr, psz, size);
}

// String equality comparison operator
bool runtime::RuntimeString::operator==(const runtime::RuntimeString& str) const noexcept
{
    // Self-comparison optimization
    if (RUNTIME_CORE_UNLIKELY(this == &str))
    {
        return true;
    }

    // Fast size comparison
    const bool thisUsingHeap = isUsingHeap();
    const std::size_t size = thisUsingHeap ? getHeapSize() : getSSOSize();

    // Fast rejection for different sizes
    if (RUNTIME_CORE_UNLIKELY(size != str.Size()))
    {
        return false;
    }

    // Empty string optimization
    if (RUNTIME_CORE_UNLIKELY(size == 0))
    {
        return true;
    }

    // Content comparison for equal-length strings (most common path)
    const char* thisStr = thisUsingHeap ? getHeapPtr() : getSSoPtr();

    return std::memcmp(thisStr, str.c_str(), size) == 0;
}

// RuntimeStringView equality comparison operator
bool runtime::RuntimeString::operator==(const RuntimeStringView& strView) const noexcept
{
    // Fast size comparison
    const bool thisUsingHeap = isUsingHeap();
    const std::size_t size = thisUsingHeap ? getHeapSize() : getSSOSize();

    // Fast rejection for different sizes
    if (RUNTIME_CORE_UNLIKELY(size != strView.size()))
    {
        return false;
    }

    // Empty string optimization
    if (RUNTIME_CORE_UNLIKELY(size == 0))
    {
        return true;
    }

    // Content comparison for equal-length strings (most common path)
    const char* thisStr = thisUsingHeap ? getHeapPtr() : getSSoPtr();
    return std::memcmp(thisStr, strView.data(), size) == 0;
}

// RuntimeStringView inequality comparison operator
bool runtime::RuntimeString::operator!=(const RuntimeStringView& strView) const noexcept
{
    return !(*this == strView);
}

// Bounds-checked mutable character access
char& runtime::RuntimeString::at(const std::size_t index)
{
    const bool usingHeap = isUsingHeap();
    const std::size_t currentSize = usingHeap ? getHeapSize() : getSSOSize();

    if (RUNTIME_CORE_UNLIKELY(index >= currentSize))
    {
        throw std::out_of_range("runtime::RuntimeString::at: index out of range");
    }

    char* dataPtr = usingHeap ? getHeapPtr() : getSSoPtr();
    return dataPtr[index];
}

// Bounds-checked read-only character access
char runtime::RuntimeString::at(const std::size_t index) const
{
    const bool usingHeap = isUsingHeap();
    const std::size_t currentSize = usingHeap ? getHeapSize() : getSSOSize();

    if (RUNTIME_CORE_UNLIKELY(index >= currentSize))
    {
        throw std::out_of_range("runtime::RuntimeString::at: index out of range");
    }

    const char* dataPtr = usingHeap ? getHeapPtr() : getSSoPtr();
    return dataPtr[index];
}

// Find last occurrence of character in range [0, pos). This class accepts
// content with embedded '\0' bytes (the
// (src,len) constructor documents this), so all character search must work
// on the explicit byte range, not the implicit C-string. We therefore use
// memrchr / a manual backward scan, never strrchr (which stops at the first
// '\0' and would also wrongly hit the trailing terminator when looking for
// '\0' itself).
std::size_t runtime::RuntimeString::RFind(const char c, const std::size_t pos) const noexcept
{
    const bool usingHeap = isUsingHeap();
    const std::size_t size = usingHeap ? getHeapSize() : getSSOSize();

    if (RUNTIME_CORE_UNLIKELY(size == 0))
    {
        return npos;
    }

    const char* const str = usingHeap ? getHeapPtr() : getSSoPtr();
    const std::size_t searchPos = (pos > size) ? size : pos;

#ifdef __GLIBC__
    const char* const p = static_cast<const char*>(memrchr(str, c, searchPos));
    return p ? static_cast<std::size_t>(p - str) : npos;
#else
    for (std::size_t i = searchPos; i-- > 0;)
    {
        if (RUNTIME_CORE_UNLIKELY(str[i] == c))
        {
            return i;
        }
    }
    return npos;
#endif
}

// Find last occurrence of character (full string, byte-range aware).
std::size_t runtime::RuntimeString::RFind(const char c) const noexcept
{
    const bool usingHeap = isUsingHeap();
    const std::size_t size = usingHeap ? getHeapSize() : getSSOSize();

    if (RUNTIME_CORE_UNLIKELY(size == 0))
    {
        return npos;
    }

    const char* const str = usingHeap ? getHeapPtr() : getSSoPtr();
#ifdef __GLIBC__
    const char* const p = static_cast<const char*>(memrchr(str, c, size));
    return p ? static_cast<std::size_t>(p - str) : npos;
#else
    for (std::size_t i = size; i-- > 0;)
    {
        if (RUNTIME_CORE_UNLIKELY(str[i] == c))
        {
            return i;
        }
    }
    return npos;
#endif
}

// Find first occurrence of character from position. memchr is byte-range
// aware so this correctly handles embedded '\0' in the content and does NOT
// return size() when searching for '\0' (matches std::string::find semantics).
std::size_t runtime::RuntimeString::Find(const char c, const std::size_t pos) const noexcept
{
    const bool usingHeap = isUsingHeap();
    const std::size_t currentSize = usingHeap ? getHeapSize() : getSSOSize();

    if (RUNTIME_CORE_UNLIKELY(pos >= currentSize))
    {
        return npos;
    }

    const char* const str = usingHeap ? getHeapPtr() : getSSoPtr();
    const char* const p = static_cast<const char*>(std::memchr(str + pos, c, currentSize - pos));
    return p ? static_cast<std::size_t>(p - str) : npos;
}

// Find first occurrence of C-string pattern.
// The pattern psz keeps C-string semantics (NUL-terminated). The haystack is
// scanned over its explicit byte range so that content with embedded '\0' is
// matched correctly past the first NUL.
std::size_t runtime::RuntimeString::Find(const char* psz) const noexcept
{
    if (RUNTIME_CORE_UNLIKELY(psz == nullptr))
    {
        return npos;
    }

    if (RUNTIME_CORE_UNLIKELY(*psz == '\0'))
    {
        return 0;
    }

    const std::size_t haySize = Size();
    const std::size_t needleLen = std::strlen(psz);
    if (RUNTIME_CORE_UNLIKELY(needleLen > haySize))
    {
        return npos;
    }

    const char* const str = isUsingHeap() ? getHeapPtr() : getSSoPtr();
    const char* const result = std::search(str, str + haySize, psz, psz + needleLen);
    return (result == str + haySize) ? npos : static_cast<std::size_t>(result - str);
}

void runtime::RuntimeString::Clear() noexcept
{
    Release();
    InitializeEmptySSO();
}

// Assign new content to string
void runtime::RuntimeString::Assign(const char* src, const std::size_t len) noexcept
{
    // Handle empty input - early validation
    if (RUNTIME_CORE_UNLIKELY(!src || !len))
    {
        Clear();
        return;
    }

    // Check overflow - extremely rare case
    if (RUNTIME_CORE_UNLIKELY(len > SIZE_MAX - 1))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Assign: length too large, len={}", len);
        return;
    }

    const std::size_t requiredCapacity = len + 1;

    // Cache storage state directly from members for optimal performance
    // Accessing union members directly avoids function call overhead
    const bool usingHeap = isUsingHeap();
    char* const currentPtr = usingHeap ? m_heap.m_ptr : m_sso.m_data;
    const std::size_t currentCapacity = usingHeap ? m_heap.m_capacity : SSO_BUFFER_SIZE;

    // Check self-reference once and cache result
    const bool selfReference = this->isSelfReference(src, len);

    // Fast path: reuse existing buffer - most common case
    if (RUNTIME_CORE_LIKELY(requiredCapacity <= currentCapacity))
    {
        // Heap to SSO optimization path
        if (RUNTIME_CORE_UNLIKELY(usingHeap && requiredCapacity <= SSO_BUFFER_SIZE))
        {
            if (RUNTIME_CORE_UNLIKELY(selfReference))
            {
                RevertToSSOSelfRef(src, len);
            }
            else
            {
                RevertToSSONonSelfRef(src, len);
            }
            return;
        }

        // In-place copy with optimized memory operation
        // Must use memmove for self-reference due to potential overlap
        if (RUNTIME_CORE_UNLIKELY(selfReference))
        {
            std::memmove(currentPtr, src, len);
        }
        else
        {
            std::memcpy(currentPtr, src, len);
        }
        currentPtr[len] = '\0';

        // Update size based on current storage type
        if (usingHeap)
        {
            setHeapSize(len);
        }
        else
        {
            setSSOSize(len);
        }
        return;
    }

    // Slow path: reallocation needed
    const std::size_t newCapacity = CalculateGrowthCapacity(currentCapacity, requiredCapacity);
    char* newBuffer = nullptr;

    // Optimized realloc path for heap strings without self-reference
    // Only attempt realloc if not self-referencing (realloc might move memory)
    if (RUNTIME_CORE_LIKELY(usingHeap && !selfReference))
    {
        // Save information BEFORE realloc (currentPtr becomes invalid after realloc)
        const char* const oldPtr = currentPtr;
        const std::size_t oldCapacity = currentCapacity;
        const std::size_t srcOffset = static_cast<std::size_t>(src - oldPtr);
        const bool srcInBuffer = (src >= oldPtr && src < oldPtr + oldCapacity);

        // Use realloc-via-traits correctly (allocator instance routed for stateful allocators)
        newBuffer = static_cast<char*>(DoRealloc(currentPtr, currentCapacity, newCapacity));
        if (RUNTIME_CORE_LIKELY(newBuffer))
        {
            // Check if realloc moved the buffer (src might be dangling)
            if (RUNTIME_CORE_UNLIKELY(newBuffer != oldPtr && srcInBuffer))
            {
                // Adjust src pointer to new buffer location
                src = newBuffer + srcOffset;
            }

            // Realloc succeeded - direct copy and finalize
            std::memcpy(newBuffer, src, len);
            newBuffer[len] = '\0';
            InitializeFromHeapStorage(newBuffer, newCapacity, len);
            return;
        }
        // Realloc failed, fall through to Allocate
    }

    // Fallback: allocate new buffer
    newBuffer = static_cast<char*>(DoAllocate(newCapacity));
    if (RUNTIME_CORE_UNLIKELY(!newBuffer))
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Memory allocation failed in Assign: requested {} bytes", newCapacity);
        return;
    }

    // Optimized data copy with minimal branching
    if (RUNTIME_CORE_UNLIKELY(selfReference))
    {
        std::memmove(newBuffer, src, len);
    }
    else
    {
        std::memcpy(newBuffer, src, len);
    }

    // Clean up old buffer if needed
    if (usingHeap)
    {
        DoFree(currentPtr, currentCapacity);
    }

    newBuffer[len] = '\0';
    InitializeFromHeapStorage(newBuffer, newCapacity, len);
}

// Append characters to string
// clang-format off
void runtime::RuntimeString::Append(const char* src, const std::size_t len) noexcept
{
    // Early return for empty input - most predictable branch
    if (RUNTIME_CORE_UNLIKELY(!src || len == 0))
    {
        return;
    }

    // Single heap check and cache all state to minimize function calls
    const bool usingHeap = isUsingHeap();
    // Use getHeapSize() to correctly handle the flag bit (masked out on Little Endian)
    // The compiler will optimize this call as getHeapSize() is inline
    const std::size_t currentSize = usingHeap ? getHeapSize() : static_cast<std::size_t>(m_sso.m_sizeAndFlags & SIZE_MASK);
    const std::size_t currentCapacity = usingHeap ? m_heap.m_capacity : SSO_BUFFER_SIZE;
    char* const currentPtr = usingHeap ? m_heap.m_ptr : m_sso.m_data;

    // Overflow protection - extremely rare case
    if (RUNTIME_CORE_UNLIKELY(currentSize >= SIZE_MAX - len - 1))
        RUNTIME_CORE_UNLIKELY_ATTR
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Append: length overflow, currentSize={}, len={}", currentSize, len);
            return;
        }

    const std::size_t newSize = currentSize + len;
    const std::size_t requiredCapacity = newSize + 1;

    // Fast path: sufficient capacity - most common case
    if (RUNTIME_CORE_LIKELY(requiredCapacity <= currentCapacity))
    {
        // In-place append using memcpy
        // memcpy is safe here even for self-reference because the source range [src, src+len)
        // is strictly before the destination range [currentPtr+currentSize, currentPtr+newSize)
        // in any valid Append scenario (you cannot append data that starts AFTER the current end).
        std::memcpy(currentPtr + currentSize, src, len);

        currentPtr[newSize] = '\0';

        // Update size based on current storage type
        if (usingHeap) RUNTIME_CORE_LIKELY_ATTR
        {
            setHeapSize(newSize);
        }
        else RUNTIME_CORE_UNLIKELY_ATTR
        {
            setSSOSize(newSize);
        }
        return;
    }

    // Slow path: reallocation needed
    // Calculate isSelfReference only when needed for Realloc logic
    const bool selfReference = this->isSelfReference(src, len);
    const std::size_t newCapacity = CalculateGrowthCapacity(currentCapacity, requiredCapacity);
    char* newBuffer = nullptr;

    // Try realloc first for heap strings (most efficient path)
    if (RUNTIME_CORE_LIKELY(usingHeap && !selfReference))
    {
        // Save information BEFORE realloc
        const char* const oldPtr = currentPtr;
        const std::size_t oldCapacity = currentCapacity;
        const std::size_t srcOffset = static_cast<std::size_t>(src - oldPtr);
        const bool srcInBuffer = (src >= oldPtr && src < oldPtr + oldCapacity);

        newBuffer = static_cast<char*>(DoRealloc(currentPtr, currentCapacity, newCapacity));
        if (RUNTIME_CORE_LIKELY(newBuffer))
        {
            // Check if realloc moved the buffer (src might be dangling)
            if (RUNTIME_CORE_UNLIKELY(newBuffer != oldPtr && srcInBuffer))
            {
                src = newBuffer + srcOffset;
            }

            // Realloc succeeded - append new data and update
            std::memcpy(newBuffer + currentSize, src, len);
            newBuffer[newSize] = '\0';
            InitializeFromHeapStorage(newBuffer, newCapacity, newSize);
            return;
        }
    }

    // Fallback: allocate new buffer
    newBuffer = static_cast<char*>(DoAllocate(newCapacity));
    if (RUNTIME_CORE_UNLIKELY(!newBuffer))
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Memory allocation failed in Append: requested {} bytes", newCapacity);
        return;
    }

    // Copy existing data first
    std::memcpy(newBuffer, currentPtr, currentSize);

    // Append new data
    // src is still valid here even if it points to currentPtr/m_sso.m_data,
    // because we haven't freed currentPtr or overwritten *this yet.
    std::memcpy(newBuffer + currentSize, src, len);

    // Clean up old buffer if needed
    if (RUNTIME_CORE_LIKELY(usingHeap))
    {
        DoFree(currentPtr, currentCapacity);
    }

    // Finalize new buffer
    newBuffer[newSize] = '\0';
    InitializeFromHeapStorage(newBuffer, newCapacity, newSize);
}
// clang-format on

// Compare string with character array
bool runtime::RuntimeString::isEqual(const char* p, const std::size_t len) const noexcept
{
    // Check for invalid input parameters
    if (RUNTIME_CORE_UNLIKELY(p == nullptr || len == 0))
    {
        return empty();
    }

    // Get current string size (calculate once for efficiency)
    const std::size_t currentSize = isUsingHeap() ? getHeapSize() : getSSOSize();

    // Fast path: only compare content if lengths match
    // This avoids unnecessary memory comparison
    if (currentSize == len)
    {
        // Use efficient binary memory comparison (most common path)
        const char* const str = isUsingHeap() ? getHeapPtr() : getSSoPtr();
        return std::memcmp(str, p, len) == 0;
    }

    // Lengths differ, strings cannot be equal
    return false;
}

// Remove characters from string beginning
void runtime::RuntimeString::TrimLeft(const std::size_t size) noexcept
{
    // Boundary check, if trim size is 0 or string is empty, return directly
    if (RUNTIME_CORE_UNLIKELY(size == 0 || empty()))
    {
        return;
    }

    const std::size_t currentSize = isUsingHeap() ? getHeapSize() : getSSOSize();

    // If the trim size exceeds the string length, clear the string
    if (RUNTIME_CORE_UNLIKELY(size >= currentSize))
    {
        Clear();
        return;
    }

    // Get source and destination pointers
    const char* const currentStr = isUsingHeap() ? getHeapPtr() : getSSoPtr();
    const char* const src = currentStr + size;
    const std::size_t newSize = currentSize - size;

    // Handle conversion between heap and SSO modes
    if (isUsingHeap())
    {
        if (newSize + 1 <= SSO_BUFFER_SIZE)
        {
            // Use optimized self-reference version since src points to our buffer
            RevertToSSOSelfRef(src, newSize);
        }
        else
        {
            // For cases that remain on heap, use memmove to avoid overlap issues
            std::memmove(getHeapPtr(), src, newSize + 1);
            setHeapSize(newSize); // Update heap mode size
        }
    }
    else
    {
        // Simple character movement for SSO mode
        std::memmove(getSSoPtr(), src, newSize + 1);
        setSSOSize(newSize); // Update SSO mode size
    }
}

// Remove leading whitespace characters
void runtime::RuntimeString::TrimLeft() noexcept
{
    // Handle empty string case
    const std::size_t currentSize = isUsingHeap() ? getHeapSize() : getSSOSize();
    if (RUNTIME_CORE_UNLIKELY(currentSize == 0))
    {
        return; // No trimming needed for an empty string
    }

    // Get pointers to string data for efficient iteration
    char* p = isUsingHeap() ? getHeapPtr() : getSSoPtr();
    const char* const pStart = p;
    const char* const pEnd = p + currentSize;

    // Scan forward to find first non-whitespace character
    // Cast to unsigned char to handle extended ASCII characters correctly
    while (p < pEnd && std::isspace(static_cast<unsigned char>(*p)))
    {
        ++p;
    }

    // If we moved past the start, trim the identified whitespace
    // This effectively deletes all leading whitespace characters
    if (p > pStart)
    {
        TrimLeft(static_cast<std::size_t>(p - pStart));
    }
}

// Remove characters from string end
void runtime::RuntimeString::TrimRight(const std::size_t size) noexcept
{
    // Early return for no-op case
    if (RUNTIME_CORE_UNLIKELY(size == 0))
    {
        return;
    }

    // Get current storage mode and size
    const bool usingHeap = isUsingHeap();
    const std::size_t currentSize = usingHeap ? getHeapSize() : getSSOSize();

    // Handle complete clear case - trim size exceeds string size
    if (RUNTIME_CORE_UNLIKELY(size >= currentSize))
    {
        Clear();
        return;
    }

    // Calculate new size after trimming
    const std::size_t newSize = currentSize - size;

    // Process based on current storage mode (heap or SSO)
    if (usingHeap)
    {
        // Case 1: New size would fit in SSO buffer - convert from heap to SSO
        if (newSize + 1 <= SSO_BUFFER_SIZE)
        {
            const char* const currentData = getHeapPtr();
            RevertToSSOSelfRef(currentData, newSize);
            return;
        }

        // Case 2: Direct truncation - place null terminator and update size
        getHeapPtr()[newSize] = '\0';
        setHeapSize(newSize); // Update heap mode size directly
    }
    else
    {
        // Case 3: Already using SSO buffer - direct truncation
        getSSoPtr()[newSize] = '\0';
        setSSOSize(newSize); // Update SSO mode size directly
    }
}

// Remove trailing whitespace characters
void runtime::RuntimeString::TrimRight() noexcept
{
    // Get current storage mode and size
    const bool usingHeap = isUsingHeap();
    const std::size_t currentSize = usingHeap ? getHeapSize() : getSSOSize();
    if (RUNTIME_CORE_UNLIKELY(currentSize == 0))
    {
        return; // No trimming needed for an empty string
    }

    // Get pointers to the start and end of the string data
    char* const pStart = usingHeap ? getHeapPtr() : getSSoPtr();
    char* p = pStart + currentSize - 1; // Position at the last character

    // Scan backward to find the last non-whitespace character
    // Cast to unsigned char to handle extended ASCII characters correctly
    while (p >= pStart && std::isspace(static_cast<unsigned char>(*p)))
    {
        --p;
    }

    // Calculate the number of whitespace characters at the end
    // Add +1 because p points to the last non-whitespace character
    const std::size_t numSpaces = static_cast<std::size_t>((pStart + currentSize - 1) - p);

    // If trailing whitespace was found, trim it
    if (numSpaces > 0)
        TrimRight(numSpaces);
}

// Convert string to uppercase
void runtime::RuntimeString::MakeUpper() noexcept
{
    // Get current storage mode and size
    const bool usingHeap = isUsingHeap();
    const std::size_t currentSize = usingHeap ? getHeapSize() : getSSOSize();
    if (RUNTIME_CORE_UNLIKELY(currentSize == 0))
    {
        return;
    }

    // Get pointer to string data for direct character manipulation
    char* p = usingHeap ? getHeapPtr() : getSSoPtr();

    // Iterate through each character in the string
    for (std::size_t i = 0; i < currentSize; ++i)
    {
        // Check if character is a lowercase ASCII letter
        if (p[i] >= 'a' && p[i] <= 'z')
        {
            // Convert to uppercase by subtracting ASCII difference (32)
            p[i] -= ('a' - 'A');
        }
    }
}

// Convert string to lowercase
void runtime::RuntimeString::MakeLower() noexcept
{
    // Get current storage mode and size
    const bool usingHeap = isUsingHeap();
    const std::size_t currentSize = usingHeap ? getHeapSize() : getSSOSize();
    if (RUNTIME_CORE_UNLIKELY(currentSize == 0))
    {
        return;
    }

    // Get pointer to string data for direct character manipulation
    char* p = usingHeap ? getHeapPtr() : getSSoPtr();

    // Iterate through each character in the string
    for (std::size_t i = 0; i < currentSize; ++i)
    {
        // Check if character is an uppercase ASCII letter
        if (p[i] >= 'A' && p[i] <= 'Z')
        {
            // Convert to lowercase by adding ASCII difference (32)
            p[i] += ('a' - 'A');
        }
    }
}

// Resize string to specified length
void runtime::RuntimeString::resize(const std::size_t size, const char c) noexcept
{
    const bool usingHeap = isUsingHeap();
    const std::size_t currentSize = usingHeap ? getHeapSize() : getSSOSize();

    // Early return for no-op case
    if (size == currentSize)
    {
        return;
    }

    // Case 1: Shrinking the string
    if (size < currentSize)
    {
        TrimRight(currentSize - size);
        return;
    }

    // Case 2: Expanding the string (size > currentSize)
    // Overflow guard for size + 1
    if (RUNTIME_CORE_UNLIKELY(size > SIZE_MAX - 1))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Resize: requested size too large: {}", size);
        return;
    }

    const std::size_t requiredCapacity = size + 1; // +1 for null terminator

    // Use unified capacity management to ensure sufficient space
    if (!EnsureCapacity(requiredCapacity, true)) // preserve existing content
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Resize: failed to ensure capacity for size={}", size);
        return; // Leave string unchanged on capacity failure
    }

    // Get buffer pointer (may have changed after EnsureCapacity)
    char* buffer = isUsingHeap() ? getHeapPtr() : getSSoPtr();

    // Fill the new portion with the specified character
    std::memset(buffer + currentSize, c, size - currentSize);

    // Set null terminator and update size
    buffer[size] = '\0';
    if (isUsingHeap())
    {
        setHeapSize(size);
    }
    else
    {
        setSSOSize(size);
    }
}

// Three-way string comparison
int runtime::RuntimeString::compare(const runtime::RuntimeString& other) const noexcept
{
    const std::size_t thisSize = isUsingHeap() ? getHeapSize() : getSSOSize();
    const std::size_t otherSize = other.Size();
    const std::size_t compareLength = std::min(thisSize, otherSize);

    // Compare content up to the shorter length
    const char* const thisStr = isUsingHeap() ? getHeapPtr() : getSSoPtr();
    const int result = std::memcmp(thisStr, other.c_str(), compareLength);

    if (result != 0)
        return result; // Content differs

    // Content is identical up to compareLength, use size as tiebreaker
    if (thisSize < otherSize)
    {
        return -1;
    }
    if (thisSize > otherSize)
    {
        return 1;
    }
    return 0; // Completely equal
}

// Three-way comparison with C-string.
// Byte-range correct: memcmp over min(thisSize, strlen(psz)) followed by a
// size tiebreaker - this matches std::string::compare semantics even when the
// content holds embedded '\0' (strcmp would otherwise stop at the first NUL).
int runtime::RuntimeString::compare(const char* psz) const noexcept
{
    const std::size_t thisSize = isUsingHeap() ? getHeapSize() : getSSOSize();

    if (RUNTIME_CORE_UNLIKELY(!psz))
    {
        // Any string (including empty) is greater than nullptr
        return thisSize > 0 ? 1 : 0;
    }

    const std::size_t otherSize = std::strlen(psz);
    const std::size_t compareLength = thisSize < otherSize ? thisSize : otherSize;

    const char* const thisStr = isUsingHeap() ? getHeapPtr() : getSSoPtr();
    if (compareLength > 0)
    {
        const int result = std::memcmp(thisStr, psz, compareLength);
        if (result != 0)
        {
            return result;
        }
    }

    if (thisSize < otherSize)
    {
        return -1;
    }
    if (thisSize > otherSize)
    {
        return 1;
    }
    return 0;
}

// Get last character in string
char runtime::RuntimeString::Back() const noexcept
{
    const std::size_t currentSize = isUsingHeap() ? getHeapSize() : getSSOSize();
    if (RUNTIME_CORE_LIKELY(currentSize > 0))
    {
        const char* const str = isUsingHeap() ? getHeapPtr() : getSSoPtr();
        return str[currentSize - 1];
    }

    return '\0';
}

// Private helper function for path appending logic
void runtime::RuntimeString::AppendPathImpl(const char* ptr, std::size_t len) noexcept
{
    // Define platform-appropriate path separator
#ifdef _WIN32
    constexpr char PATH_SEPARATOR = '\\';
#else
    constexpr char PATH_SEPARATOR = '/';
#endif

    // Check if original string already ends with a separator
    const bool hasTrailingSeparator = !empty() &&
        (Back() == '/' || Back() == '\\');

    // If input is empty/null, add at most one separator
    if (RUNTIME_CORE_UNLIKELY(!ptr || len == 0))
    {
        if (!hasTrailingSeparator)
        {
            *this += PATH_SEPARATOR;
        }
        return;
    }

    // Find the first non-separator character in the input
    std::size_t startPos = 0;

    // Skip all leading separators (both '/' and '\\')
    while (startPos < len &&
           (ptr[startPos] == '/' || ptr[startPos] == '\\'))
    {
        ++startPos;
    }

    // If the entire input consists only of separators
    if (startPos >= len)
    {
        // Just add a separator if we don't already have one
        if (!hasTrailingSeparator)
        {
            *this += PATH_SEPARATOR;
        }
        return;
    }

    // Add separator if current string doesn't end with one
    if (!hasTrailingSeparator)
    {
        *this += PATH_SEPARATOR;
    }

    // Append the path component without leading separators
    Append(ptr + startPos, len - startPos);
}

// Create substring from position to end.
// Propagate *this's allocator to the new string so PMR-backed strings stay
// bound to the same memory_resource as the parent.
runtime::RuntimeString runtime::RuntimeString::Substr(const std::size_t off) const noexcept
{
    const std::size_t currentSize = isUsingHeap() ? getHeapSize() : getSSOSize();
    if (RUNTIME_CORE_LIKELY(off < currentSize))
    {
        const char* const str = isUsingHeap() ? getHeapPtr() : getSSoPtr();
        return runtime::RuntimeString(str + off, currentSize - off);
    }

    return runtime::RuntimeString();
}

// Create substring with specified position and length
runtime::RuntimeString runtime::RuntimeString::Substr(const std::size_t off, const std::size_t count) const noexcept
{
    const std::size_t size = isUsingHeap() ? getHeapSize() : getSSOSize();

    if (RUNTIME_CORE_LIKELY(off < size))
    {
        const std::size_t availableChars = size - off;
        const std::size_t actualCount = (count < availableChars) ? count : availableChars;

        const char* const str = isUsingHeap() ? getHeapPtr() : getSSoPtr();
        return runtime::RuntimeString(str + off, actualCount);
    }

    return runtime::RuntimeString();
}

// Create string view from position to end
runtime::RuntimeStringView runtime::RuntimeString::StrView(const std::size_t off) const noexcept
{
    const std::size_t currentSize = isUsingHeap() ? getHeapSize() : getSSOSize();
    if (RUNTIME_CORE_LIKELY(off < currentSize))
    {
        const char* const str = isUsingHeap() ? getHeapPtr() : getSSoPtr();
        return {str + off, currentSize - off};
    }

    return {};
}

// Create string view with specified position and length
runtime::RuntimeStringView runtime::RuntimeString::StrView(const std::size_t off, const std::size_t count) const noexcept
{
    const std::size_t size = isUsingHeap() ? getHeapSize() : getSSOSize();

    // Check if starting position is within bounds
    if (RUNTIME_CORE_LIKELY(off < size))
    {
        // Calculate how many characters are available from off to the end
        const std::size_t availableChars = size - off;

        // Use the minimum of requested count and available characters
        const std::size_t actualCount = (count < availableChars) ? count : availableChars;

        // Create a string view from the character array starting at offset with the calculated length
        const char* const str = isUsingHeap() ? getHeapPtr() : getSSoPtr();
        return {str + off, actualCount};
    }

    // Return empty string view if offset is out of bounds
    return {};
}

// Shrink capacity to fit current size
void runtime::RuntimeString::ShrinkFit() noexcept
{
    // Early return if already using SSO (Small String Optimization)
    // No shrinking needed as SSO is already the most memory-efficient
    if (!isUsingHeap())
    {
        return; // Local buffer, no need to shrink
    }

    // Get current string properties
    const std::size_t currentSize = getHeapSize();
    const std::size_t requiredCapacity = currentSize + 1; // Include null terminator

    // Case 1: String is small enough to fit in SSO buffer
    // Convert from heap storage to SSO for maximum efficiency
    if (requiredCapacity <= SSO_BUFFER_SIZE)
    {
        // Check if the heap pointer is a self-reference to choose the correct function
        if (this->isSelfReference(getHeapPtr(), currentSize))
        {
            RevertToSSOSelfRef(getHeapPtr(), currentSize);
        }
        else
        {
            RevertToSSONonSelfRef(getHeapPtr(), currentSize);
        }
        return;
    }

    // Case 2: String must remain on heap, but potentially with smaller allocation
    // Only shrink if there's meaningful memory to reclaim
    if (getHeapCapacity() > requiredCapacity)
    {
        // Allocate new right-sized buffer
        char* newBuffer = static_cast<char*>(DoAllocate(requiredCapacity));
        if (RUNTIME_CORE_UNLIKELY(!newBuffer))
        {
            RUNTIME_CORE_SYS_ERROR_LOG("Memory allocation failed in ShrinkFit: requested {} bytes", requiredCapacity);
            return; // Keep original allocation on failure
        }

        // Copy string content including null terminator
        std::memcpy(newBuffer, getHeapPtr(), currentSize + 1);

        // Release old buffer and update state
        DoFree(getHeapPtr(), getHeapCapacity());

        // Use parent class atomic operation for heap initialization
        InitializeFromHeapStorage(newBuffer, requiredCapacity, currentSize);
    }
    // Case 3: Current heap allocation is already optimal - do nothing
}

void runtime::RuntimeString::replace(const std::size_t pos, const std::size_t count, const char* psz) noexcept
{
    const std::size_t oldSize = isUsingHeap() ? getHeapSize() : getSSOSize();

    // 1. Check if position is within bounds
    if (pos > oldSize)
    {
        // Position is out of range, no operation needed
        return;
    }

    // 2. Adjust count to avoid overflow - use local variable
    const std::size_t actualCount = std::min(count, oldSize - pos);

    // 3. Handle null or empty replacement string
    if (!psz || *psz == '\0')
    {
        // Equivalent to deletion
        erase(pos, actualCount);
        return;
    }

    const std::size_t replaceLen = std::strlen(psz);

    // 4. Handle self-reference by copying to a temporary buffer
    const char* src = psz;
    char* tempBuffer = nullptr;
    if (this->isSelfReference(psz, replaceLen))
    {
        tempBuffer = static_cast<char*>(DoAllocate(replaceLen + 1));
        if (RUNTIME_CORE_UNLIKELY(!tempBuffer))
        {
            RUNTIME_CORE_SYS_ERROR_LOG("Replace: temp allocation failed: {} bytes", replaceLen + 1);
            return;
        }
        std::memcpy(tempBuffer, psz, replaceLen);
        tempBuffer[replaceLen] = '\0';
        src = tempBuffer;
    }

    // Check overflow in new size calculation
    // newSize = oldSize - actualCount + replaceLen
    // Equivalent to: oldSize + replaceLen - actualCount
    if (RUNTIME_CORE_UNLIKELY(replaceLen > SIZE_MAX - oldSize ||
                     oldSize + replaceLen < actualCount))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Replace: size calculation overflow, oldSize={}, count={}, replaceLen={}",
                          oldSize, actualCount, replaceLen);
        return;
    }

    const std::size_t newSize = oldSize - actualCount + replaceLen;

    // Ensure capacity
    if (!EnsureCapacity(newSize + 1, true)) // +1 for null terminator, preserve content
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Replace: failed to ensure capacity for newSize={}", newSize);
        if (tempBuffer)
        {
            DoFree(tempBuffer, replaceLen + 1);
        }
        return; // Leave string unchanged on capacity failure
    }

    // After EnsureCapacity(), the internal buffer pointer might have changed
    char* pBuf = isUsingHeap() ? getHeapPtr() : getSSoPtr();

    // 6. Move tail data to the new position (if necessary)
    if (const std::size_t tailCount = oldSize - (pos + actualCount); tailCount > 0)
    {
        std::memmove(pBuf + pos + replaceLen, pBuf + pos + actualCount, tailCount);
    }

    // 7. Insert new data into the position
    std::memcpy(pBuf + pos, src, replaceLen);
    pBuf[newSize] = '\0';
    // 8. Update size and null-terminate
    if (isUsingHeap())
    {
        setHeapSize(newSize);
    }
    else
    {
        setSSOSize(newSize);
    }

    if (tempBuffer)
    {
        DoFree(tempBuffer, replaceLen + 1);
    }
}

// Insert string at specified position
void runtime::RuntimeString::insert(const std::size_t pos, const char* psz) noexcept
{
    // Handle null/empty input
    if (!psz || *psz == '\0')
    {
        return;
    }

    const std::size_t insertLen = std::strlen(psz);
    if (insertLen == 0)
    {
        return;
    }

    const std::size_t oldSize = isUsingHeap() ? getHeapSize() : getSSOSize();

    // Clamp position
    const std::size_t actualPos = std::min(pos, oldSize);

    // Calculate new size
    // Check for integer overflow
    if (RUNTIME_CORE_UNLIKELY(insertLen > SIZE_MAX - oldSize))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Insert: length overflow, oldSize={}, insertLen={}", oldSize, insertLen);
        return;
    }

    const std::size_t newSize = oldSize + insertLen;

    // Handle self-insertion
    const char* src = psz;
    char* tempBuffer = nullptr;
    if (this->isSelfReference(psz, insertLen))
    {
        tempBuffer = static_cast<char*>(DoAllocate(insertLen + 1));
        if (RUNTIME_CORE_UNLIKELY(!tempBuffer))
        {
            RUNTIME_CORE_SYS_ERROR_LOG("Insert: temp allocation failed: {} bytes", insertLen + 1);
            return;
        }
        std::memcpy(tempBuffer, psz, insertLen);
        tempBuffer[insertLen] = '\0';

        src = tempBuffer;
    }

    // Ensure sufficient capacity using unified capacity management
    if (!EnsureCapacity(newSize + 1, true)) // +1 for null terminator, preserve content
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Insert: failed to ensure capacity for newSize={}", newSize);
        if (tempBuffer)
        {
            DoFree(tempBuffer, insertLen + 1);
        }
        return; // Leave string unchanged on capacity failure
    }

    // Get updated pointer
    char* pBuf = isUsingHeap() ? getHeapPtr() : getSSoPtr();

    // Move tail if needed
    if (const std::size_t tailCount = oldSize - actualPos; tailCount > 0)
    {
        std::memmove(pBuf + actualPos + insertLen, pBuf + actualPos, tailCount);
    }

    // Insert data
    std::memcpy(pBuf + actualPos, src, insertLen);
    pBuf[newSize] = '\0';
    // Update size
    if (isUsingHeap())
    {
        setHeapSize(newSize);
    }
    else
    {
        setSSOSize(newSize);
    }

    if (tempBuffer)
    {
        DoFree(tempBuffer, insertLen + 1);
    }
}

void runtime::RuntimeString::erase(const std::size_t pos, const std::size_t count) noexcept
{
    const std::size_t oldSize = isUsingHeap() ? getHeapSize() : getSSOSize();

    // Handle early returns
    if (pos >= oldSize || count == 0)
    {
        return;
    }

    // Full erasure optimization
    if (pos == 0 && count >= oldSize)
    {
        Clear();
        return;
    }

    // Calculate deletion length
    const std::size_t actualCount = (count == npos) ? (oldSize - pos) : std::min(count, oldSize - pos);
    const std::size_t newSize = oldSize - actualCount;

    // Process tail
    if (const std::size_t tailStart = pos + actualCount; tailStart < oldSize)
    {
        char* buf = isUsingHeap() ? getHeapPtr() : getSSoPtr();
        std::memmove(buf + pos, buf + tailStart, oldSize - tailStart);
    }

    // Update and fallback to SSO
    if (isUsingHeap() && newSize + 1 <= SSO_BUFFER_SIZE)
    {
        RevertToSSOSelfRef(getHeapPtr(), newSize);
    }
    else
    {
        char* buf = isUsingHeap() ? getHeapPtr() : getSSoPtr();
        buf[newSize] = '\0';
        if (isUsingHeap())
        {
            setHeapSize(newSize);
        }
        else
        {
            setSSOSize(newSize);
        }
    }
}

// Swap contents.
void runtime::RuntimeString::swap(runtime::RuntimeString& other) noexcept
{
    // Handle self-swap
    if (RUNTIME_CORE_LIKELY(this != &other))
    {
        const bool thisUsingHeap = isUsingHeap();
        const bool otherUsingHeap = other.isUsingHeap();
        if (thisUsingHeap == otherUsingHeap)
        {
            if (thisUsingHeap)
            {
                SwapHeapStorage(other);
            }
            else
            {
                SwapSSOStorage(other);
            }
            return;
        }

        runtime::RuntimeString temp(std::move(*this));
        *this = std::move(other);
        other = std::move(temp);
    }
}

// Ensure string has at least specified capacity
bool runtime::RuntimeString::EnsureCapacity(const std::size_t requiredCapacity, const bool preserveContent) noexcept
{
    const bool currentlyUsingHeap = isUsingHeap();
    const std::size_t currentCapacity = currentlyUsingHeap ? getHeapCapacity() : SSO_BUFFER_SIZE;
    const std::size_t currentSize = currentlyUsingHeap ? getHeapSize() : getSSOSize();
    const char* srcPtr = currentlyUsingHeap ? getHeapPtr() : getSSoPtr();

    // If current capacity is sufficient, return success
    if (requiredCapacity <= currentCapacity)
    {
        return true;
    }

    // Calculate new capacity with growth factor
    const std::size_t newCapacity = CalculateGrowthCapacity(currentCapacity, requiredCapacity);

    // Allocate new memory
    char* newBuffer = static_cast<char*>(DoAllocate(newCapacity));
    if (RUNTIME_CORE_UNLIKELY(!newBuffer))
    {
        RUNTIME_CORE_SYS_ERROR_LOG("Memory allocation failed in EnsureCapacity: requested {} bytes", newCapacity);
        return false;
    }

    // Handle content preservation
    if (preserveContent && currentSize > 0)
    {
        std::memcpy(newBuffer, srcPtr, currentSize + 1); // Include null terminator
    }
    else
    {
        newBuffer[0] = '\0'; // Ensure null termination
    }

    // Release old heap memory if using heap storage
    if (currentlyUsingHeap)
    {
        DoFree(getHeapPtr(), getHeapCapacity());
    }

    // Update string state to use new heap buffer using parent class atomic operation
    const std::size_t newSize = preserveContent ? currentSize : 0;
    InitializeFromHeapStorage(newBuffer, newCapacity, newSize);

    return true;
}

// Prepare writable buffer with specified capacity
char* runtime::RuntimeString::PrepareBuffer(const std::size_t capacity) noexcept
{
    // Input validation - zero capacity is acceptable for clearing
    if (RUNTIME_CORE_UNLIKELY(capacity == 0))
    {
        Clear(); // Simply clear and return SSO buffer
        return getSSoPtr();
    }

    // Overflow guard for capacity + 1 (null terminator).
    if (RUNTIME_CORE_UNLIKELY(capacity > SIZE_MAX - 1))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("PrepareBuffer: capacity too large: {}", capacity);
        return nullptr;
    }

    // We must reserve one extra byte for null terminator
    const std::size_t requiredCapacity = capacity + 1;

    // Check for excessive allocation to prevent memory exhaustion
    constexpr std::size_t MAX_REASONABLE_CAPACITY = (SIZE_MAX >> 1);
    if (RUNTIME_CORE_UNLIKELY(requiredCapacity > MAX_REASONABLE_CAPACITY))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("PrepareBuffer: capacity too large: {} (requiredCapacity={})", capacity, requiredCapacity);
        return nullptr;
    }

    // Enhanced state validation: verify internal consistency before modification
    const bool wasUsingHeap = isUsingHeap();
    const std::size_t currentCapacity = wasUsingHeap ? getHeapCapacity() : SSO_BUFFER_SIZE;

    // Additional state checks for heap mode
    if (wasUsingHeap)
    {
        const char* heapPtr = getHeapPtr();
        const std::size_t heapSize = getHeapSize();

        // Verify heap pointer is not null and size is within capacity
        if (RUNTIME_CORE_UNLIKELY(!heapPtr || heapSize >= currentCapacity))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("PrepareBuffer: invalid heap state - ptr={}, size={}, capacity={}",
                              static_cast<const void*>(heapPtr), heapSize, currentCapacity);
            return nullptr;
        }
    }

    // Try to use existing buffer if capacity is sufficient
    if (RUNTIME_CORE_LIKELY(requiredCapacity <= currentCapacity))
    {
        char* const buffer = wasUsingHeap ? getHeapPtr() : getSSoPtr();
        buffer[0] = '\0';
        if (wasUsingHeap)
        {
            setHeapSize(0);
        }
        else
        {
            setSSOSize(0);
        }
        return buffer;
    }

    // Need to expand capacity - use EnsureCapacity with content preservation disabled
    if (RUNTIME_CORE_UNLIKELY(!EnsureCapacity(requiredCapacity, false)))
    {
        RUNTIME_CORE_SYS_ERROR_LOG("PrepareBuffer: failed to ensure capacity {}", requiredCapacity);
        return nullptr;
    }

    // Return the appropriate buffer pointer after successful reallocation
    return isUsingHeap() ? getHeapPtr() : getSSoPtr();
}

void runtime::RuntimeString::CommitSize(const std::size_t actualSize) noexcept
{
    const bool usingHeap = isUsingHeap();
    const std::size_t currentCapacity = usingHeap ? getHeapCapacity() : SSO_BUFFER_SIZE;
    const std::size_t currentSize = usingHeap ? getHeapSize() : getSSOSize();
    char* const bufferPtr = usingHeap ? getHeapPtr() : getSSoPtr();

    // Enhanced validation: ensure committed size doesn't exceed capacity
    if (RUNTIME_CORE_UNLIKELY(actualSize >= currentCapacity))
    {
        if (RUNTIME_CORE_LIKELY(bufferPtr != nullptr) && currentSize < currentCapacity)
        {
            bufferPtr[currentSize] = '\0';
        }
        RUNTIME_CORE_RUN_ERROR_LOG("CommitSize: actualSize {} exceeds capacity {}", actualSize, currentCapacity);
        return; // Maintain current state instead of corrupting
    }

    // Enhanced state validation: verify buffer integrity
    if (RUNTIME_CORE_UNLIKELY(!bufferPtr))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("CommitSize: invalid buffer pointer in {} mode",
                          usingHeap ? "heap" : "SSO");
        return;
    }

    // Additional heap-specific validation
    if (usingHeap)
    {
        const std::size_t heapCapacity = getHeapCapacity();
        // Verify heap capacity is reasonable (not corrupted)
        if (RUNTIME_CORE_UNLIKELY(heapCapacity == 0 || heapCapacity > SIZE_MAX / 2))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("CommitSize: suspicious heap capacity {}", heapCapacity);
            return;
        }
    }

    // Update size and ensure null termination
    if (usingHeap)
    {
        setHeapSize(actualSize);
    }
    else
    {
        setSSOSize(actualSize);
    }

    // Ensure proper null termination
    bufferPtr[actualSize] = '\0';
}

// Calculate growth capacity
std::size_t runtime::RuntimeString::CalculateGrowthCapacity(const std::size_t currentCapacity, const std::size_t requiredCapacity) noexcept
{
    // Ensure minimum size
    const std::size_t targetCapacity = std::max(requiredCapacity, MIN_GROWTH_CAPACITY);

    std::size_t grownCapacity;

    if (currentCapacity < SMALL_BUFFER_THRESHOLD)
    {
        // Small buffers: 2x growth
        if (RUNTIME_CORE_UNLIKELY(currentCapacity > (SIZE_MAX >> 1)))
        {
            RUNTIME_CORE_RUN_WARNING_LOG("CalculateGrowthCapacity: overflow in 2x growth, using minimal capacity. currentCapacity={}", currentCapacity);
            return requiredCapacity;
        }
        grownCapacity = currentCapacity * GROWTH_FACTOR_SMALL;
    }
    else
    {
        // Large buffers: 1.25x growth = NUM/DEN
        if (RUNTIME_CORE_UNLIKELY(currentCapacity > (SIZE_MAX - (currentCapacity / GROWTH_FACTOR_LARGE_DEN))))
        {
            RUNTIME_CORE_RUN_WARNING_LOG("CalculateGrowthCapacity: overflow in 1.25x growth, using minimal capacity. currentCapacity={}", currentCapacity);
            return requiredCapacity;
        }
        grownCapacity = currentCapacity + (currentCapacity * GROWTH_FACTOR_LARGE_NUM) / GROWTH_FACTOR_LARGE_DEN;
    }

    return std::max(grownCapacity, targetCapacity);
}

// Check pointer range overlap
bool runtime::RuntimeString::isSelfReference(const char* ptr, const std::size_t len) const noexcept
{
    RUNTIME_CORE_ASSERT(ptr != nullptr && "IsSelfReference: ptr parameter cannot be null");

    // Zero-length range cannot overlap
    if (RUNTIME_CORE_UNLIKELY(len == 0))
    {
        return false;
    }

    // Get current buffer range (works for both SSO and heap modes)
    const char* const bufStart = c_str();
    const char* const bufEnd = bufStart + Size();

    // Check if ranges [ptr, ptr+len) and [bufStart, bufEnd) overlap
    return (ptr < bufEnd) && (ptr + len > bufStart);
}

// Convert heap string to SSO (self-reference case)
void runtime::RuntimeString::RevertToSSOSelfRef(const char* src, const std::size_t size) noexcept
{
    // Input validation (debug builds only, since this is internal and pre-conditions are known)
    RUNTIME_CORE_ASSERT(src != nullptr && "RevertToSSOSelfRef: src parameter cannot be null");
    RUNTIME_CORE_ASSERT(size + 1 <= SSO_BUFFER_SIZE && "RevertToSSOSelfRef: string too large for SSO buffer");
    RUNTIME_CORE_ASSERT(isUsingHeap() && "RevertToSSOSelfRef: object must be using heap storage");
    RUNTIME_CORE_ASSERT(this->isSelfReference(src, size) && "RevertToSSOSelfRef: src must be self-reference");

    // Self-reference case: use temporary buffer (no redundant checking)
    char tempBuffer[SSO_BUFFER_SIZE];
    char* const oldPtr = getHeapPtr();
    const std::size_t oldCapacity = getHeapCapacity();

    // Copy to temporary buffer first
    if (size > 0)
    {
        std::memcpy(tempBuffer, src, size);
    }
    tempBuffer[size] = '\0';

    // Release heap memory
    DoFree(oldPtr, oldCapacity);

    // Use parent class atomic operation for SSO initialization
    InitializeFromSSOStorage(tempBuffer, size);
}

// Convert heap string to SSO (non-self-reference case)
void runtime::RuntimeString::RevertToSSONonSelfRef(const char* src, const std::size_t size) noexcept
{
    // Input validation (debug builds only, since this is internal and pre-conditions are known)
    RUNTIME_CORE_ASSERT_MSG(src != nullptr, "RevertToSSONonSelfRef: src parameter cannot be null");
    RUNTIME_CORE_ASSERT_MSG(size + 1 <= SSO_BUFFER_SIZE, "RevertToSSONonSelfRef: string too large for SSO buffer");
    RUNTIME_CORE_ASSERT_MSG(isUsingHeap(), "RevertToSSONonSelfRef: object must be using heap storage");
    RUNTIME_CORE_ASSERT_MSG(!this->isSelfReference(src, size), "RevertToSSONonSelfRef: src must NOT be self-reference");

    // Non-self-reference case: direct copy (maximum performance)
    DoFree(getHeapPtr(), getHeapCapacity());

    // Use parent class atomic operation for SSO initialization
    InitializeFromSSOStorage(src, size);
}

// String concatenation operator.
// The result string inherits *this's allocator (matters for stateful allocators
// like PMR where the bytes must be owned by the same memory_resource). The
// heap buffer for the result is allocated through the RESULT string (which
// is non-const), keeping operator+ const-correct.
runtime::RuntimeString runtime::RuntimeString::operator+(const runtime::RuntimeString& other) const noexcept
{
    const bool thisUsingHeap = isUsingHeap();
    const std::size_t thisSize = thisUsingHeap ? getHeapSize() : getSSOSize();
    const char* thisSrc = thisUsingHeap ? getHeapPtr() : getSSoPtr();
    const std::size_t otherSize = other.Size();

    // Handle empty cases efficiently. Both branches MUST yield a string bound
    // to *this's allocator (the operator+ contract). For stateful allocators
    // like std::pmr::polymorphic_allocator a plain `return other;` would
    // silently switch the result's memory_resource to other's, which is a
    // contract violation - construct an allocator-aware copy instead.
    if (RUNTIME_CORE_UNLIKELY(thisSize == 0))
    {
        return runtime::RuntimeString(other);
    }
    if (RUNTIME_CORE_UNLIKELY(otherSize == 0))
    {
        return *this;
    }

    // Check for overflow
    if (RUNTIME_CORE_UNLIKELY(thisSize > SIZE_MAX - otherSize - 1))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("operator+: size overflow, thisSize={}, otherSize={}", thisSize, otherSize);
        return runtime::RuntimeString(); // Empty string with our allocator
    }

    const std::size_t totalSize = thisSize + otherSize;

    // Create result with our allocator so any heap allocation is bound to it.
    runtime::RuntimeString result;
    if (totalSize + 1 <= SSO_BUFFER_SIZE)
    {
        // Default-constructed result is already in empty-SSO mode, so we can
        // write the concatenation straight into its SSO buffer and just bump
        // the SSO size flag. This avoids the extra memcpy through a stack
        // tempBuffer that the previous implementation used.
        char* const dst = result.getSSoPtr();
        std::memcpy(dst, thisSrc, thisSize);
        std::memcpy(dst + thisSize, other.c_str(), otherSize);
        dst[totalSize] = '\0';
        result.setSSOSize(totalSize);
    }
    else
    {
        // Use heap allocation via the result's (non-const) allocator path.
        char* ptr = static_cast<char*>(result.DoAllocate(totalSize + 1));
        if (RUNTIME_CORE_LIKELY(ptr))
        {
            std::memcpy(ptr, thisSrc, thisSize);
            std::memcpy(ptr + thisSize, other.c_str(), otherSize);
            ptr[totalSize] = '\0';
            result.InitializeFromHeapStorage(ptr, totalSize + 1, totalSize);
        }
        // If allocation fails, result remains empty (default constructed)
    }

    return result;
}

// Concatenate with C-string
runtime::RuntimeString runtime::RuntimeString::operator+(const char* other) const noexcept
{
    if (RUNTIME_CORE_UNLIKELY(!other))
    {
        return *this;
    }

    const std::size_t otherSize = std::strlen(other);
    if (RUNTIME_CORE_UNLIKELY(otherSize == 0))
    {
        return *this;
    }

    const bool thisUsingHeap = isUsingHeap();
    const std::size_t thisSize = thisUsingHeap ? getHeapSize() : getSSOSize();

    if (RUNTIME_CORE_UNLIKELY(thisSize == 0))
    {
        return runtime::RuntimeString(other, otherSize);
    }

    // Check for overflow
    if (RUNTIME_CORE_UNLIKELY(thisSize > SIZE_MAX - otherSize - 1))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("operator+: size overflow, thisSize={}, otherSize={}", thisSize, otherSize);
        return runtime::RuntimeString();
    }

    const std::size_t totalSize = thisSize + otherSize;
    const char* thisSrc = thisUsingHeap ? getHeapPtr() : getSSoPtr();

    runtime::RuntimeString result;
    if (totalSize + 1 <= SSO_BUFFER_SIZE)
    {
        // Write directly into result's SSO buffer (default-constructed result
        // is already in empty-SSO mode). Saves one memcpy compared to going
        // through a stack temporary.
        char* const dst = result.getSSoPtr();
        std::memcpy(dst, thisSrc, thisSize);
        std::memcpy(dst + thisSize, other, otherSize);
        dst[totalSize] = '\0';
        result.setSSOSize(totalSize);
    }
    else
    {
        char* ptr = static_cast<char*>(result.DoAllocate(totalSize + 1));
        if (RUNTIME_CORE_LIKELY(ptr))
        {
            std::memcpy(ptr, thisSrc, thisSize);
            std::memcpy(ptr + thisSize, other, otherSize);
            ptr[totalSize] = '\0';
            result.InitializeFromHeapStorage(ptr, totalSize + 1, totalSize);
        }
    }

    return result;
}

// Assign from null-terminated C-string
void runtime::RuntimeString::Assign(const char* src) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(!src))
    {
        Clear();
        return;
    }

    Assign(src, std::strlen(src));
}

// Compare with single character
bool runtime::RuntimeString::operator==(const char c) const noexcept
{
    const bool usingHeap = isUsingHeap();
    const std::size_t currentSize = usingHeap ? getHeapSize() : getSSOSize();
    const char* const str = usingHeap ? getHeapPtr() : getSSoPtr();
    return (1 == currentSize) && ((*str) == c);
}

// Return iterator to end
runtime::RuntimeString::iterator runtime::RuntimeString::end() noexcept
{
    const bool usingHeap = isUsingHeap();
    const std::size_t currentSize = usingHeap ? getHeapSize() : getSSOSize();
    char* const str = usingHeap ? getHeapPtr() : getSSoPtr();
    return str + currentSize;
}

// Return const iterator to end
runtime::RuntimeString::const_iterator runtime::RuntimeString::end() const noexcept
{
    const bool usingHeap = isUsingHeap();
    const std::size_t currentSize = usingHeap ? getHeapSize() : getSSOSize();
    const char* const str = usingHeap ? getHeapPtr() : getSSoPtr();
    return str + currentSize;
}

std::size_t std::hash<runtime::RuntimeString>::operator()(const runtime::RuntimeString& s) const noexcept
{
    return std::hash<std::string_view>{}(std::string_view(s.c_str(), s.Size()));
}

// Convert to string_view
runtime::RuntimeString::operator std::string_view() const noexcept
{
    const bool usingHeap = isUsingHeap();
    const char* const str = usingHeap ? getHeapPtr() : getSSoPtr();
    const std::size_t len = usingHeap ? getHeapSize() : getSSOSize();
    return std::string_view(str, len);
}

// Return pointer to end (compatibility method)
char* runtime::RuntimeString::End() noexcept
{
    const bool usingHeap = isUsingHeap();
    char* const str = usingHeap ? getHeapPtr() : getSSoPtr();
    const std::size_t len = usingHeap ? getHeapSize() : getSSOSize();
    return str + len;
}

// Swap SSO storage with another string
void runtime::RuntimeString::SwapSSOStorage(runtime::RuntimeString& other) noexcept
{
    // Swap the entire SSO storage by copying content
    decltype(m_sso) temp;
    std::memcpy(&temp, &m_sso, sizeof(m_sso));
    std::memcpy(&m_sso, &other.m_sso, sizeof(m_sso));
    std::memcpy(&other.m_sso, &temp, sizeof(m_sso));
}

// Swap heap storage with another string
void runtime::RuntimeString::SwapHeapStorage(runtime::RuntimeString& other) noexcept
{
    // Swap the entire heap union
    auto temp = m_heap;
    m_heap = other.m_heap;
    other.m_heap = temp;
}

// Release heap-allocated memory
void runtime::RuntimeString::Release() noexcept
{
    // Only free memory if we're actually using heap storage
    if (isUsingHeap())
    {
        DoFree(m_heap.m_ptr, m_heap.m_capacity);
    }
    // Normalize to a clean empty SSO state
    InitializeEmptySSO();
}

// StartsWith: string_view overload
bool runtime::RuntimeString::StartsWith(const RuntimeStringView& prefix) const noexcept
{
    const std::size_t thisSize = Size();
    const std::size_t preSize = prefix.size();
    if (preSize == 0)
    {
        return true;
    }
    if (preSize > thisSize)
    {
        return false;
    }
    const char* const base = isUsingHeap() ? getHeapPtr() : getSSoPtr();
    return std::memcmp(base, prefix.data(), preSize) == 0;
}

// StartsWith: C-string overload
bool runtime::RuntimeString::StartsWith(const char* psz) const noexcept
{
    if (psz == nullptr || *psz == '\0')
    {
        return true;
    }
    return StartsWith(RuntimeStringView(psz));
}

// EndsWith: string_view overload
bool runtime::RuntimeString::EndsWith(const RuntimeStringView& suffix) const noexcept
{
    const std::size_t thisSize = Size();
    const std::size_t sufSize = suffix.size();
    if (sufSize == 0)
    {
        return true;
    }
    if (sufSize > thisSize)
    {
        return false;
    }
    const char* const base = isUsingHeap() ? getHeapPtr() : getSSoPtr();
    return std::memcmp(base + (thisSize - sufSize), suffix.data(), sufSize) == 0;
}

// EndsWith: C-string overload
bool runtime::RuntimeString::EndsWith(const char* psz) const noexcept
{
    if (psz == nullptr || *psz == '\0')
    {
        return true;
    }
    return EndsWith(RuntimeStringView(psz));
}

// Contains: string_view overload (handles non-null-terminated content)
bool runtime::RuntimeString::Contains(const RuntimeStringView& needle) const noexcept
{
    const std::size_t nSize = needle.size();
    if (nSize == 0)
    {
        return true;
    }
    const std::size_t hSize = Size();
    if (nSize > hSize)
    {
        return false;
    }

    const char* const hay = isUsingHeap() ? getHeapPtr() : getSSoPtr();
    const char* const ndl = needle.data();

    // Use std::search which may use optimized algorithms
    const char* result = std::search(hay, hay + hSize, ndl, ndl + nSize);
    return result != (hay + hSize);
}

// Contains: C-string overload
bool runtime::RuntimeString::Contains(const char* psz) const noexcept
{
    if (psz == nullptr || *psz == '\0')
    {
        return true;
    }
    return Find(psz) != npos;
}

// TrimPrefix: remove prefix when present
void runtime::RuntimeString::TrimPrefix(const RuntimeStringView& prefix) noexcept
{
    if (prefix.size() == 0)
    {
        return;
    }
    if (StartsWith(prefix))
        erase(0, prefix.size());
}

// TrimSuffix: remove suffix when present
void runtime::RuntimeString::TrimSuffix(const RuntimeStringView& suffix) noexcept
{
    if (suffix.size() == 0)
    {
        return;
    }
    const std::size_t thisSize = Size();
    const std::size_t sufSize = suffix.size();
    if (sufSize <= thisSize && EndsWith(suffix))
        erase(thisSize - sufSize, sufSize);
}

// Replace all occurrences of 'from' with 'to'.
// Two fixes vs the previous implementation:
//   1. The temporary `out` now inherits *this's allocator. Otherwise, in a
//      PMR-backed setup, the temporary would be built on the default
//      memory_resource and the final `*this = std::move(out)` would degrade
//      into a deep copy because move-assignment must respect unequal
//      allocators - turning every ReplaceAll into "allocate twice + copy".
//   2. Substring search is performed over the explicit byte range of the
//      haystack (std::search), so content with embedded '\0' is no longer
//      silently truncated at the first NUL.
// `from`/`to` remain C-string parameters (NUL-terminated), matching the
// existing public API contract.
void runtime::RuntimeString::ReplaceAll(const char* from, const char* to) noexcept
{
    if (from == nullptr || *from == '\0')
        return; // avoid infinite loop on empty pattern

    const std::size_t srcLen = Size();
    const std::size_t fromLen = std::strlen(from);
    const std::size_t toLen = (to && *to) ? std::strlen(to) : 0;

    if (fromLen > srcLen)
    {
        return;
    }

    const char* const src = c_str();
    const char* const end = src + srcLen;

    // Count occurrences for an exact capacity estimate (byte-range scan).
    std::size_t count = 0;
    {
        const char* cur = src;
        while (cur <= end - fromLen)
        {
            const char* pos = std::search(cur, end, from, from + fromLen);
            if (pos == end)
            {
                break;
            }
            ++count;
            cur = pos + fromLen;
        }
    }

    if (count == 0)
    {
        return;
    }

    std::size_t finalSize;
    if (toLen >= fromLen)
    {
        finalSize = srcLen + count * (toLen - fromLen);
    }
    else
    {
        finalSize = srcLen - count * (fromLen - toLen);
    }

    // Build into a temporary so the original stays unchanged on allocation failure.
    RuntimeString out;
    out.reserve(finalSize);
    if (RUNTIME_CORE_UNLIKELY(out.Capacity() < finalSize))
    {
        // Keep the original string unchanged if we cannot reserve enough space
        // to build the full replacement result.
        RUNTIME_CORE_SYS_ERROR_LOG("ReplaceAll: reserve failed for finalSize={}", finalSize);
        return;
    }

    const char* cur = src;
    while (cur < end)
    {
        const char* pos = (cur <= end - fromLen)
                              ? std::search(cur, end, from, from + fromLen)
                              : end;
        if (pos == end)
        {
            out.Append(cur, static_cast<std::size_t>(end - cur));
            break;
        }
        out.Append(cur, static_cast<std::size_t>(pos - cur));
        if (toLen > 0)
            out.Append(to, toLen);
        cur = pos + fromLen;
    }

    *this = std::move(out);
}

// Convert to std::string
runtime::RuntimeString::operator std::string() const
{
    const bool usingHeap = isUsingHeap();
    const char* const str = usingHeap ? getHeapPtr() : getSSoPtr();
    const std::size_t len = usingHeap ? getHeapSize() : getSSOSize();
    return std::string(str, len);
}

std::ostream& operator<<(std::ostream& os, const runtime::RuntimeString& sdpStr)
{
    os << std::string_view(sdpStr.c_str(), sdpStr.Size());
    return os;
}

// Access character at index (no bounds checking)

void* runtime::RuntimeString::DoAllocate(std::size_t size) noexcept
{
    return RUNTIME_CORE_SIZE_MALLOC(size);
}

void runtime::RuntimeString::DoFree(void* ptr, std::size_t size) noexcept
{
    RUNTIME_CORE_SIZE_FREE(ptr, size);
}

void* runtime::RuntimeString::DoRealloc(void* ptr, std::size_t oldSize, std::size_t newSize) noexcept
{
    return RUNTIME_CORE_SIZE_REALLOC(ptr, oldSize, newSize);
}
